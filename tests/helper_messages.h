#pragma once

#include <vector>

#include "arpa/inet.h"
#include "common/message.h"
#include "flatbuffers/flatbuffers.h"
#include "message_generated.h"

inline std::vector<uint8_t> generate_valid_network_stream(
    int num_messages = 1) {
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

inline flatbuffers::FlatBufferBuilder generate_telemetry_builder() {
  flatbuffers::FlatBufferBuilder builder(1024);

  uint16_t expected_id{64};
  uint8_t expected_status{1};
  uint64_t expected_timestamp{1700000000};
  float expected_value{420.123f};

  // create a telemetry payload
  auto telemetry_offset =
      middleware::CreateTelemetry(builder, expected_id, expected_status,
                                  expected_timestamp, expected_value);

  // place into a message
  auto message_offset = middleware::CreateMessage(
      builder, middleware::Payload_Telemetry, telemetry_offset.Union());

  builder.Finish(message_offset);

  return builder;
}