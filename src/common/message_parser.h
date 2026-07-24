#pragma once

#include <cstdint>
#include <functional>
#include <span>
#include <vector>

#include "message.h"
#include "message_generated.h"

namespace middleware {

/**
 * @brief result from message parsing
 */
struct parse_result {
  bool protocol_error{false};       // true if magic bytes are wrong
  size_t bytes_consumed{0};         // number of bytes to erase from the buffer
  const Message* message{nullptr};  // pointer to the valid flatbuffer
};

/**
 * @brief Message Parsing class
 */
class MessageParser {
 public:
  enum class Result { Success, ProtocolViolation };

  /**
   * @brief process some data for messages
   */
  Result process_data(std::vector<uint8_t>& data,
                      const MessageCallback& callback);

 private:
  /**
   * @brief extract a message frame from some data
   */
  parse_result extract_frame(std::span<const uint8_t> data);
};

}  // namespace middleware
