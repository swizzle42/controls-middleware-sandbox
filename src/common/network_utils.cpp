#include "network_utils.h"

#include <fcntl.h>
#include <netdb.h>

#include <stdexcept>
#include <string>

namespace middleware::network {

UniqueFd create_tcp_listener(std::string_view address, uint16_t port) {
  std::string port_str = std::to_string(port);
  struct addrinfo hints{}, *listener_info, *p;

  // get a socket and bind it
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_STREAM;

  if (getaddrinfo(address.data(), port_str.c_str(), &hints, &listener_info) !=
      0) {
    throw std::runtime_error("failed to resolve address info");
  }

  UniqueFd listener_fd;

  for (p = listener_info; p != nullptr; p = p->ai_next) {
    int raw_fd = socket(p->ai_family, p->ai_socktype, p->ai_protocol);
    if (raw_fd < 0) continue;

    listener_fd = UniqueFd(raw_fd);

    int yes = 1;
    setsockopt(listener_fd.get(), SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(int));
    fcntl(listener_fd.get(), F_SETFL, O_NONBLOCK);

    if (bind(listener_fd.get(), p->ai_addr, p->ai_addrlen) < 0) {
      // if we fail to bind, close the socket and try the next
      listener_fd.reset();
      continue;
    }

    break;  // successfully bound
  }

  freeaddrinfo(listener_info);

  if (!listener_fd.is_valid()) {
    throw std::runtime_error("failed to create and bind socket");
  }

  if (listen(listener_fd.get(), 10) == -1) {
    throw std::runtime_error("failed to listen on port");
  }

  return listener_fd;
}

UniqueFd create_tcp_publisher(std::string_view address, uint16_t port) {
  std::string port_str = std::to_string(port);
  struct addrinfo hints{}, *publisher_info, *p;

  // get a socket and bind it
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_STREAM;

  if (getaddrinfo(address.data(), port_str.c_str(), &hints, &publisher_info) !=
      0) {
    throw std::runtime_error("failed to resolve address info");
  }

  UniqueFd publisher_fd;

  for (p = publisher_info; p != nullptr; p = p->ai_next) {
    int raw_fd = socket(publisher_info->ai_family, publisher_info->ai_socktype,
                        publisher_info->ai_protocol);
    if (raw_fd < 0) continue;

    publisher_fd = UniqueFd(raw_fd);

    if (connect(publisher_fd.get(), p->ai_addr, p->ai_addrlen) < 0) {
      publisher_fd.reset();
      continue;
    }

    break;  // successfully connected
  }

  freeaddrinfo(publisher_info);

  if (!publisher_fd.is_valid()) {
    throw std::runtime_error("failed to create and connect to socket");
  }

  return publisher_fd;
}

}  // namespace middleware::network
