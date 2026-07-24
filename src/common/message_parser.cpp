#include "message_parser.h"

#include <arpa/inet.h>

#include <cstring>

#include "message.h"
#include "utility/logging.h"

static const char* TAG = "message_parser";

namespace middleware {

MessageParser::Result MessageParser::process_data(
    std::vector<uint8_t>& message_buffer, const MessageCallback& callback) {
  size_t total_bytes_consumed = 0;

  while (total_bytes_consumed < message_buffer.size()) {
    // create a span of the remaining bytes to consume
    std::span<const uint8_t> data_span(
        message_buffer.begin() + total_bytes_consumed,
        message_buffer.size() - total_bytes_consumed);

    // extract a frame from this data span
    parse_result result = extract_frame(data_span);

    // protocol error occurs, stream is out of sync
    if (result.protocol_error) {
      LOG_ERROR(TAG)
          << "protocol violation: stream out of sync, clearing buffer.";
      message_buffer.clear();
      return Result::ProtocolViolation;
    }

    // insufficient data
    if (result.bytes_consumed == 0) {
      LOG_DEBUG(TAG) << "insufficient data to construct message, breaking.";
      break;
    }

    // success, delegate to callback
    if (result.message != nullptr) {
      LOG_DEBUG(TAG) << "message constructed, delegating to callback.";
      callback(*(result.message));
    } else {
      LOG_WARN(TAG) << "payload verification failed, dropping frame.";
    }

    // increase the total bytes consumed by what we have just processed
    total_bytes_consumed += result.bytes_consumed;
  }

  // clear the bytes consumed from the buffer
  if (total_bytes_consumed > 0) {
    message_buffer.erase(message_buffer.begin(),
                         message_buffer.begin() + total_bytes_consumed);
  }

  return Result::Success;
}

parse_result MessageParser::extract_frame(std::span<const uint8_t> data) {
  // check if we have sufficient data to read a message header
  if (data.size() < sizeof(message_header)) {
    return {.protocol_error = false, .bytes_consumed = 0};
  }

  // read the header data
  message_header header;
  std::memcpy(&header, data.data(), sizeof(message_header));

  // extract data from the header
  uint16_t magic = ntohs(header.magic);
  uint32_t payload_length = ntohl(header.payload_length);

  // validate the header
  if (magic != magic_val) {
    return {.protocol_error = true};
  }

  // check if we have sufficient data to read a message
  uint32_t total_packet_size = sizeof(message_header) + payload_length;
  if (data.size() < total_packet_size) {
    return {.protocol_error = false, .bytes_consumed = 0};
  }

  // we have sufficient data, verify it
  const uint8_t* payload_ptr = data.data() + sizeof(message_header);
  flatbuffers::Verifier verifier(payload_ptr, payload_length);

  if (!VerifyMessageBuffer(verifier)) {
    // buffer verification failed, drop the entire message
    LOG_WARN(TAG) << "message verifier failed, no message retrieved.";
    return {.protocol_error = false,
            .bytes_consumed = total_packet_size,
            .message = nullptr};
  }

  // we have enough data to produce a valid message
  return {.protocol_error = false,
          .bytes_consumed = total_packet_size,
          .message = GetMessage(payload_ptr)};
}
}  // namespace middleware
