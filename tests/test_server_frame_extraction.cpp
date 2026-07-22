#include <flatbuffers/flatbuffers.h>
#include <server.h>
#include <telemetry_generated.h>

#include <catch2/catch_test_macros.hpp>
#include <cstring>
#include <span>
#include <vector>

#include "arpa/inet.h"
#include "controls_middleware/packet.h"

std::vector<uint8_t> generate_valid_network_packet() {
  flatbuffers::FlatBufferBuilder builder(1024);

  auto telemetry = controls_middleware::CreateTelemetry(builder, 101, 1,
                                                        1234567890, 123.456f);

  auto message = controls_middleware::CreateMessage(
      builder, controls_middleware::Payload_Telemetry, telemetry.Union());

  builder.Finish(message);

  uint32_t payload_length = builder.GetSize();

  controls_middleware::control_frame_header header;
  header.magic = htons(controls_middleware::magic_val);
  header.version = 1;
  header.msg_type = controls_middleware::msg_type_enum::TELEMETRY;
  header.seq_num = htonl(1);
  header.payload_length = htonl(payload_length);

  std::vector<uint8_t> packet(sizeof(header) + payload_length);
  std::memcpy(packet.data(), &header, sizeof(header));
  std::memcpy(packet.data() + sizeof(header), builder.GetBufferPointer(),
              payload_length);

  return packet;
}

TEST_CASE("Parse TCP stream and extract a frame", "[network][parsing]") {
  std::vector<uint8_t> valid_packet = generate_valid_network_packet();

  SECTION("Complete, packet is successfully parsed") {
    auto result = controls_middleware::extract_frame(
        std::span<const uint8_t>(valid_packet));

    REQUIRE(result.protocol_error == false);
    REQUIRE(result.bytes_consumed == valid_packet.size());
    REQUIRE(result.message != nullptr);
  }

  SECTION("Incomplete header returns early (TCP Fragmentation)") {
    size_t partial_size = sizeof(controls_middleware::control_frame_header) - 1;
    std::span<const uint8_t> partial_payload(valid_packet.data(), partial_size);
    auto result = controls_middleware::extract_frame(partial_payload);

    REQUIRE(result.protocol_error == false);
    REQUIRE(result.bytes_consumed == 0);
    REQUIRE(result.message == nullptr);
  }

  SECTION("Incomplete payload returns early (TCP Fragmentation)") {
    size_t partial_size = sizeof(controls_middleware::control_frame_header) + 1;
    std::span<const uint8_t> partial_payload(valid_packet.data(), partial_size);
    auto result = controls_middleware::extract_frame(partial_payload);

    REQUIRE(result.protocol_error == false);
    REQUIRE(result.bytes_consumed == 0);
    REQUIRE(result.message == nullptr);
  }

  SECTION("Corrupted magic bytes trigger protocol error") {
    std::vector<uint8_t> corrupted_packet = valid_packet;
    controls_middleware::control_frame_header* bad_header =
        reinterpret_cast<controls_middleware::control_frame_header*>(
            corrupted_packet.data());
    bad_header->magic = htons(0x0000);  // incorrect magic value

    auto result = controls_middleware::extract_frame(
        std::span<const uint8_t>(corrupted_packet));

    REQUIRE(result.protocol_error == true);
  }

  SECTION("Corrupted flatbuffer is rejected: mangle root offset") {
    std::vector<uint8_t> corrupted_packet = valid_packet;
    uint8_t* payload_start = corrupted_packet.data() +
                             sizeof(controls_middleware::control_frame_header);

    // set the root offset as nonsense
    std::memset(payload_start, 0xAB, 4);

    auto result = controls_middleware::extract_frame(
        std::span<const uint8_t>(corrupted_packet));

    REQUIRE(result.protocol_error == false);
    REQUIRE(result.bytes_consumed == corrupted_packet.size());
    REQUIRE(result.message == nullptr);
  }

  SECTION(
      "Corrupted flatbuffer is rejected: payload length is greater than actual "
      "payload length") {
    std::vector<uint8_t> short_packet = valid_packet;
    controls_middleware::control_frame_header* header =
        reinterpret_cast<controls_middleware::control_frame_header*>(
            short_packet.data());

    header->payload_length = htonl(10000);

    auto result = controls_middleware::extract_frame(
        std::span<const uint8_t>(short_packet));

    REQUIRE(result.protocol_error == false);
    REQUIRE(result.bytes_consumed == 0);
    REQUIRE(result.message == nullptr);
  }

  SECTION("Corrupted flatbuffer is rejected: complete garbage payload") {
    std::vector<uint8_t> corrupted_packet = valid_packet;

    uint8_t* payload_start = corrupted_packet.data() +
                             sizeof(controls_middleware::control_frame_header);
    uint8_t payload_len = corrupted_packet.size() -
                          sizeof(controls_middleware::control_frame_header);

    // set the root offset as nonsense
    std::memset(payload_start, 0xAB, payload_len);

    auto result = controls_middleware::extract_frame(
        std::span<const uint8_t>(corrupted_packet));

    REQUIRE(result.protocol_error == false);
    REQUIRE(result.bytes_consumed == corrupted_packet.size());
    REQUIRE(result.message == nullptr);
  }

  SECTION("Corrupted flatbuffer is rejected: zero length payload") {
    std::vector<uint8_t> corrupted_packet = valid_packet;

    controls_middleware::control_frame_header* header =
        reinterpret_cast<controls_middleware::control_frame_header*>(
            corrupted_packet.data());

    header->payload_length = htonl(0);

    auto result = controls_middleware::extract_frame(
        std::span<const uint8_t>(corrupted_packet));

    REQUIRE(result.protocol_error == false);
    REQUIRE(result.bytes_consumed ==
            sizeof(controls_middleware::control_frame_header));
    REQUIRE(result.message == nullptr);
  }
}