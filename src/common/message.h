#pragma once

#include <cstdint>
#include <functional>

#include "message_generated.h"

namespace middleware {

const static uint16_t magic_val = 0xFACE;

enum class msg_type_enum : uint16_t { TELEMETRY = 1 };

#pragma pack(push, 1)
struct message_header {
  uint16_t magic;           // 2 bytes
  uint16_t version;         // 2 byte
  uint16_t msg_type;        // 2 byte
  uint32_t seq_num;         // 4 bytes
  uint32_t payload_length;  // 4 bytes
};  // 10 bytes
#pragma pack(pop)

using MessageCallback = std::function<void(const Message&)>;

}  // namespace middleware
