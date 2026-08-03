#include "client.h"

#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/uio.h>
#include <unistd.h>

#include <cstring>
#include <stdexcept>
#include <string>

#include "common/message_parser.h"
#include "utility/logging.h"

static const char* TAG = "client";

namespace middleware {
Client::Client(UniqueFd socket) : m_socket(std::move(socket)) {
  if (!m_socket.is_valid()) {
    throw std::runtime_error("Client requires a valid socket");
  }

  LOG_INFO(TAG) << "Client initialised";
}

Client::~Client() { m_socket.reset(); }

Client::Client(Client&& other) noexcept {
  m_socket = std::move(other.m_socket);
}

Client& Client::operator=(Client&& other) noexcept {
  if (this != &other) {
    m_socket = std::move(other.m_socket);
  }

  return *this;
}

// void Client::send_packet(const flatbuffers::FlatBufferBuilder& builder,
//                          const msg_type_enum msg_type, const uint32_t seq)
bool Client::send_packet(std::span<const uint8_t> payload,
                         msg_type_enum msg_type, uint32_t sequence_number) {
  // get the serialised data
  void* payload_data =
      const_cast<void*>(static_cast<const void*>(payload.data()));
  uint32_t payload_size = static_cast<uint32_t>(payload.size());

  // populate the header
  message_header header;
  header.magic = htons(magic_val);
  header.version = htons(1);
  header.msg_type = htons(static_cast<uint8_t>(msg_type));
  header.seq_num = htonl(sequence_number);
  header.payload_length = htonl(payload_size);

  // create an iovec
  struct iovec iov[2];

  // first chunk: header
  iov[0].iov_base = &header;
  iov[0].iov_len = sizeof(message_header);

  // second chunk: payload
  iov[1].iov_base = payload_data;
  iov[1].iov_len = payload_size;

  // send the data
  if (!send_all(iov, 2)) {
    LOG_ERROR(TAG) << "failed to send complete packet";
    return false;
  }

  return true;
}

void Client::start_receiving(const MessageCallback& callback) {
  m_worker_thread = std::jthread(&Client::listen_loop, this, callback);
}

bool Client::send_all(iovec* iov, int iovcnt) {
  size_t total_sent = 0;
  size_t total_to_send = 0;

  // find out how much we need to send
  for (int i = 0; i < iovcnt; ++i) {
    total_to_send += iov[i].iov_len;
  }

  while (total_sent < total_to_send) {
    ssize_t bytes_written = writev(m_socket.get(), iov, iovcnt);

    // there's been an error on write
    if (bytes_written < 0) {
      if (errno == EINTR || errno == EWOULDBLOCK) {
        LOG_WARN(TAG) << "socket buffer full, packet dropped.";
      } else {
        LOG_WARN(TAG) << "fatal write error: " << strerror(errno);
      }
      return false;
    }
    // no bytes have been written, connection closed
    if (bytes_written == 0) {
      return false;
    }
    // otherwise, increment the number of bytes written
    total_sent += bytes_written;

    size_t remaining = bytes_written;
    while (remaining > 0 && iovcnt > 0) {
      if (remaining >= iov[0].iov_len) {
        remaining -= iov[0].iov_len;
        iov++;
        iovcnt--;
      } else {
        iov[0].iov_base = static_cast<char*>(iov[0].iov_base) + remaining;
        iov[0].iov_len -= remaining;
        remaining = 0;
      }
    }
  }

  return true;
}

void Client::listen_loop(std::stop_token stop_token,
                         const MessageCallback& callback) {
  if (!m_socket.is_valid()) {
    LOG_ERROR(TAG) << "client socket isn't valid";
    return;
  }

  pollfd client_pollfd = {.fd = m_socket.get(), .events = POLLIN, .revents = 0};

  while (!stop_token.stop_requested()) {
    int ready = poll(&client_pollfd, 1, 100);

    // handle errors in poll
    if (ready < 0) {
      if (errno == EINTR) continue;
      throw std::runtime_error("Poll failed");
    }

    // no events? continue
    if (ready == 0) continue;

    // otherwise we have an event
    handle_receive(callback);
  }
}

void Client::handle_receive(const MessageCallback& callback) {
  uint8_t scratchpad[1024];
  ssize_t bytes_read = recv(m_socket.get(), scratchpad, sizeof(scratchpad), 0);

  // recv error
  if (bytes_read <= 0) {
    if (bytes_read < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
      return;
    }
    LOG_INFO(TAG) << "Server Disconnected";
    return;
  }

  // append data to internal rx buffer
  m_rx_buffer.insert(m_rx_buffer.end(), scratchpad, scratchpad + bytes_read);

  // parse the read data
  MessageParser parser;
  if (parser.process_data(m_rx_buffer, callback) ==
      MessageParser::Result::ProtocolViolation) {
    LOG_WARN(TAG) << "protocol violation";
    return;
  }

  return;
}

}  // namespace middleware
