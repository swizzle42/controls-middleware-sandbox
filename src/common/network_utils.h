#pragma once

#include <cstdint>
#include <string_view>

#include "common/unique_fd.h"

namespace middleware::network {
UniqueFd create_tcp_listener(std::string_view ip_address, uint16_t port);
UniqueFd create_tcp_publisher(std::string_view address, uint16_t port);
}  // namespace middleware::network
