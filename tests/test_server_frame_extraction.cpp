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
}