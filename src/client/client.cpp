#include "client.h"

#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/uio.h>
#include <unistd.h>

#include <cstring>
#include <stdexcept>
#include <string>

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

void Client::send_packet(const flatbuffers::FlatBufferBuilder& builder,
                         const msg_type_enum msg_type, const uint32_t seq) {
  // get the serialised data
  const uint8_t* payload_ptr = builder.GetBufferPointer();
  const uint32_t payload_size = builder.GetSize();

  // populate the header
  message_header header;
  header.magic = htons(magic_val);
  header.version = 1;
  header.msg_type = msg_type;
  header.seq_num = htonl(seq);
  header.payload_length = htonl(payload_size);

  // create an iovec
  struct iovec iov[2];

  // first chunk: header
  iov[0].iov_base = &header;
  iov[0].iov_len = sizeof(message_header);

  // second chunk: payload
  iov[1].iov_base = const_cast<uint8_t*>(payload_ptr);
  iov[1].iov_len = payload_size;

  // send the data
  if (send_all(iov, 2) == -1) {
    LOG_ERROR(TAG) << "failed to send complete packet";
    throw std::runtime_error("Client::send_packet failed");
  }
}

int Client::send_all(iovec* iov, int iovcnt) {
  size_t total_sent = 0;
  size_t total_to_send = 0;

  // find out how much we need to send
  for (int i = 0; i < iovcnt; ++i) {
    total_to_send += iov[i].iov_len;
  }

  while (total_sent < total_to_send) {
    ssize_t n = writev(m_socket.get(), iov, iovcnt);

    // there's been an error on write
    if (n < 0) {
      if (errno == EINTR) continue;
      return -1;
    }
    // no bytes have been written, connection closed
    if (n == 0) {
      return -1;
    }
    // otherwise, increment the number of bytes written
    total_sent += n;

    size_t remaining = n;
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

  return 0;
}

}  // namespace middleware
