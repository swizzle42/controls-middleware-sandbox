#include <flatbuffers/flatbuffers.h>
#include <message_generated.h>

#include <catch2/catch_test_macros.hpp>
#include <cstring>
#include <span>
#include <vector>

#include "arpa/inet.h"
#include "common/message.h"
#include "common/message_parser.h"

std::vector<uint8_t> generate_valid_network_stream(int num_messages = 1) {
  std::vector<uint8_t> stream;
  flatbuffers::FlatBufferBuilder builder(1024);

  for (int i = 0; i < num_messages; i++) {
    builder.Clear();
    auto telemetry =
        middleware::CreateTelemetry(builder, 101, 1, 1234567890, 123.456f);

    auto message = middleware::CreateMessage(
        builder, middleware::Payload_Telemetry, telemetry.Union());

    builder.Finish(message);

    uint32_t payload_length = builder.GetSize();

    middleware::message_header header;
    header.magic = htons(middleware::magic_val);
    header.version = 1;
    header.msg_type = middleware::msg_type_enum::TELEMETRY;
    header.seq_num = htonl(1);
    header.payload_length = htonl(payload_length);

    auto* header_ptr = reinterpret_cast<const uint8_t*>(&header);
    stream.insert(stream.end(), header_ptr, header_ptr + sizeof(header));

    auto* payload_ptr = builder.GetBufferPointer();
    stream.insert(stream.end(), payload_ptr, payload_ptr + payload_length);
  }

  return stream;
}

TEST_CASE("Parse TCP stream and extract a frame from a single buffered message",
          "[network][parsing]") {
  std::vector<uint8_t> fake_buffer = generate_valid_network_stream();

  middleware::MessageParser parser;
  int callback_count = 0;

  SECTION("Complete, packet is successfully parsed") {
    auto result = parser.process_data(
        fake_buffer, [&](const middleware::Message&) { callback_count++; });

    REQUIRE(result == middleware::MessageParser::Result::Success);
    REQUIRE(callback_count == 1);
    REQUIRE(fake_buffer.empty());
  }

  SECTION("Incomplete header returns early (TCP Fragmentation)") {
    size_t partial_size = sizeof(middleware::message_header) - 1;
    std::vector<uint8_t> partial_buffer(fake_buffer.begin(),
                                        fake_buffer.begin() + partial_size);
    auto result = parser.process_data(
        partial_buffer, [&](const middleware::Message&) { callback_count++; });

    REQUIRE(result == middleware::MessageParser::Result::Success);
    REQUIRE(callback_count == 0);
    REQUIRE(!partial_buffer
                 .empty());  // we should still have data in the partial buffer
  }

  SECTION("Incomplete payload returns early (TCP Fragmentation)") {
    size_t partial_size = sizeof(middleware::message_header) + 1;
    std::vector<uint8_t> partial_buffer(fake_buffer.begin(),
                                        fake_buffer.begin() + partial_size);
    auto result = parser.process_data(
        partial_buffer, [&](const middleware::Message&) { callback_count++; });

    REQUIRE(result == middleware::MessageParser::Result::Success);
    REQUIRE(callback_count == 0);
    REQUIRE(!partial_buffer
                 .empty());  // we should still have data in the partial buffer
  }

  SECTION("Corrupted magic bytes trigger protocol error") {
    std::vector<uint8_t> corrupted_packet = fake_buffer;
    middleware::message_header* bad_header =
        reinterpret_cast<middleware::message_header*>(corrupted_packet.data());
    bad_header->magic = htons(0x0000);  // incorrect magic value

    auto result = parser.process_data(
        corrupted_packet,
        [&](const middleware::Message&) { callback_count++; });

    REQUIRE(result == middleware::MessageParser::Result::ProtocolViolation);
    REQUIRE(corrupted_packet.empty());
    REQUIRE(callback_count == 0);
  }

  SECTION("Corrupted flatbuffer is rejected: mangle root offset") {
    std::vector<uint8_t> corrupted_packet = fake_buffer;
    uint8_t* payload_start =
        corrupted_packet.data() + sizeof(middleware::message_header);

    // set the root offset as nonsense
    std::memset(payload_start, 0xAB, 4);

    auto result = parser.process_data(
        corrupted_packet,
        [&](const middleware::Message&) { callback_count++; });

    REQUIRE(result == middleware::MessageParser::Result::Success);
    REQUIRE(corrupted_packet.empty());
    REQUIRE(callback_count == 0);
  }

  SECTION(
      "Corrupted flatbuffer is rejected: payload length is greater than actual "
      "payload length") {
    std::vector<uint8_t> short_packet = fake_buffer;
    middleware::message_header* header =
        reinterpret_cast<middleware::message_header*>(short_packet.data());

    header->payload_length = htonl(10000);

    auto result = parser.process_data(
        short_packet, [&](const middleware::Message&) { callback_count++; });

    REQUIRE(result == middleware::MessageParser::Result::Success);
    REQUIRE(!short_packet.empty());
    REQUIRE(callback_count == 0);
  }

  SECTION("Corrupted flatbuffer is rejected: complete garbage payload") {
    std::vector<uint8_t> corrupted_packet = fake_buffer;

    uint8_t* payload_start =
        corrupted_packet.data() + sizeof(middleware::message_header);
    uint8_t payload_len =
        corrupted_packet.size() - sizeof(middleware::message_header);

    // set the root offset as nonsense
    std::memset(payload_start, 0xAB, payload_len);

    auto result = parser.process_data(
        corrupted_packet,
        [&](const middleware::Message&) { callback_count++; });

    REQUIRE(result == middleware::MessageParser::Result::Success);
    REQUIRE(corrupted_packet.empty());
    REQUIRE(callback_count == 0);
  }

  SECTION("Corrupted flatbuffer is rejected: zero length payload") {
    std::vector<uint8_t> corrupted_packet = fake_buffer;

    middleware::message_header* header =
        reinterpret_cast<middleware::message_header*>(corrupted_packet.data());

    header->payload_length = htonl(0);

    auto result = parser.process_data(
        corrupted_packet,
        [&](const middleware::Message&) { callback_count++; });

    REQUIRE(result == middleware::MessageParser::Result::ProtocolViolation);
    REQUIRE(corrupted_packet.empty());
    REQUIRE(callback_count == 0);
  }
}

TEST_CASE("Parse TCP stream and extract frames from multiple buffered messages",
          "[network][parsing]") {
  std::vector<uint8_t> fake_buffer = generate_valid_network_stream(2);
  middleware::MessageParser parser;
  int callback_count = 0;

  SECTION("Complete, packet is successfully parsed") {
    auto result = parser.process_data(
        fake_buffer, [&](const middleware::Message&) { callback_count++; });

    REQUIRE(result == middleware::MessageParser::Result::Success);
    REQUIRE(callback_count == 2);
    REQUIRE(fake_buffer.empty());
  }

  SECTION(
      "Incomplete header on first message returns early (TCP Fragmentation)") {
    size_t partial_size = sizeof(middleware::message_header) - 1;
    std::vector<uint8_t> partial_buffer(fake_buffer.begin(),
                                        fake_buffer.begin() + partial_size);
    auto result = parser.process_data(
        partial_buffer, [&](const middleware::Message&) { callback_count++; });

    REQUIRE(result == middleware::MessageParser::Result::Success);
    REQUIRE(callback_count == 0);
    REQUIRE(!partial_buffer
                 .empty());  // we should still have data in the partial buffer
  }

  SECTION("Corrupted magic bytes trigger protocol error") {
    SECTION("First Message in Stream") {
      std::vector<uint8_t> corrupted_packet = fake_buffer;
      middleware::message_header* bad_header =
          reinterpret_cast<middleware::message_header*>(
              corrupted_packet.data());
      bad_header->magic = htons(0x0000);  // incorrect magic value

      auto result = parser.process_data(
          corrupted_packet,
          [&](const middleware::Message&) { callback_count++; });

      REQUIRE(result == middleware::MessageParser::Result::ProtocolViolation);
      REQUIRE(corrupted_packet.empty());
      REQUIRE(callback_count == 0);
    }

    SECTION("Second Message in Stream") {
      std::vector<uint8_t> corrupted_packet = fake_buffer;
      middleware::message_header* first_header =
          reinterpret_cast<middleware::message_header*>(
              corrupted_packet.data());
      middleware::message_header* bad_header =
          reinterpret_cast<middleware::message_header*>(
              corrupted_packet.data() + sizeof(middleware::message_header) +
              ntohl(first_header->payload_length));

      bad_header->magic = htons(0x0000);  // incorrect magic value

      auto result = parser.process_data(
          corrupted_packet,
          [&](const middleware::Message&) { callback_count++; });

      REQUIRE(result == middleware::MessageParser::Result::ProtocolViolation);
      REQUIRE(corrupted_packet.empty());
      REQUIRE(callback_count == 1);
    }
  }

  SECTION(
      "Corrupted magic bytes trigger protocol error clearing entire buffer") {
    std::vector<uint8_t> corrupted_packet = fake_buffer;
    middleware::message_header* bad_header =
        reinterpret_cast<middleware::message_header*>(corrupted_packet.data());
    bad_header->magic = htons(0x0000);  // incorrect magic value

    auto result = parser.process_data(
        corrupted_packet,
        [&](const middleware::Message&) { callback_count++; });

    REQUIRE(result == middleware::MessageParser::Result::ProtocolViolation);
    REQUIRE(corrupted_packet.empty());
    REQUIRE(callback_count == 0);
  }
}