#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "flatbuffers/flatbuffers.h"
#include "telemetry_generated.h"

TEST_CASE("Telemetry Message Serialisation and Deserialisation",
          "[flatbuffers][message][telemetry]") {
  flatbuffers::FlatBufferBuilder builder(1024);

  uint16_t expected_id{64};
  uint8_t expected_status{1};
  uint64_t expected_timestamp{1700000000};
  float expected_value{420.123f};

  // create a telemetry payload
  auto telemetry_offset = controls_middleware::CreateTelemetry(
      builder, expected_id, expected_status, expected_timestamp,
      expected_value);

  // place into a message
  auto message_offset = controls_middleware::CreateMessage(
      builder, controls_middleware::Payload_Telemetry,
      telemetry_offset.Union());

  builder.Finish(message_offset);

  const uint8_t* buffer_ptr = builder.GetBufferPointer();
  uint32_t buffer_size = builder.GetSize();

  REQUIRE(buffer_ptr != nullptr);
  REQUIRE(buffer_size > 0);

  // verify the message wrapper
  flatbuffers::Verifier verifier(buffer_ptr, buffer_size);
  REQUIRE(controls_middleware::VerifyMessageBuffer(verifier));

  // deserialise the telemetry message
  const controls_middleware::Message* deserialised_message =
      controls_middleware::GetMessage(buffer_ptr);

  const controls_middleware::Telemetry* deserialised_telemetry =
      static_cast<const controls_middleware::Telemetry*>(
          deserialised_message->payload());

  // verify the telemetry payload
  REQUIRE(controls_middleware::VerifyPayload(
              verifier, deserialised_telemetry,
              controls_middleware::Payload_Telemetry) == true);

  REQUIRE(deserialised_telemetry->device_id() == expected_id);
  REQUIRE(deserialised_telemetry->status() == expected_status);
  REQUIRE(deserialised_telemetry->timestamp() == expected_timestamp);
  REQUIRE(deserialised_telemetry->value() == Catch::Approx(expected_value));
}