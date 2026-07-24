#pragma once

#include <sys/uio.h>

#include <cstdint>
#include <string_view>
#include <thread>
#include <vector>

#include "common/message.h"
#include "common/unique_fd.h"
#include "flatbuffers/flatbuffers.h"

namespace middleware {

class Client {
 public:
  Client(UniqueFd socket);
  ~Client();

  // delete copy constructor and copy assignment as a
  // network client cannot belong to multiple sensors
  Client(const Client&) = delete;
  Client& operator=(const Client&) = delete;

  // allow moving the resource
  Client(Client&& other) noexcept;
  Client& operator=(Client&& other) noexcept;

  /**
   * @brief Transmit a pre-serialised payload, adding the header
   *
   * @param payload: view over serialised data
   * @param msg_type: type of message being sent
   * @param seq: sequence number for packet tracking
   * @return true if the packet is successfully queued
   */
  bool send_packet(std::span<const uint8_t> payload, msg_type_enum msg_type,
                   uint32_t sequence_number);

  /**
   * @brief Begin recieving messages
   */
  void start_receiving(const MessageCallback& on_command_received);

 private:
  // file descriptor/resource handle
  UniqueFd m_socket;

  // handle for background rx thread
  std::jthread m_worker_thread;

  // internal buffer for received data
  std::vector<uint8_t> m_rx_buffer;

  // send_all method
  bool send_all(iovec* iov, int iovcnt);

  // background listen loop
  void listen_loop(std::stop_token stop_token, const MessageCallback& callback);

  // method to handle recieved data
  void handle_receive(const MessageCallback& callback);
};
}  // namespace middleware
