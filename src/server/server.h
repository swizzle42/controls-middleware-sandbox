#pragma once

#include <poll.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <thread>

#include "common/message.h"
#include "common/unique_fd.h"

namespace middleware {
struct ClientSession {
  UniqueFd socket;
  std::vector<uint8_t> rx_buffer;

  // Constructor takes ownership of fd
  explicit ClientSession(UniqueFd&& fd) : socket(std::move(fd)) {}
};

enum class ClientAction { KeepAlive, Disconnect };

class Server {
 public:
  // constructor
  Server(UniqueFd listener_socket);

  // destructor
  ~Server();

  /**
   * @brief start the server executation loop in a background thread
   */
  void start(MessageCallback callback);

  /**
   * @brief stop the server manually
   */
  void stop();

  /**
   * @brief loop over sockets registered with the server, listening for events
   */
  void listen_loop(std::stop_token stop_token, MessageCallback callback);

  /**
   * @brief method to inject a connection to the server
   */
  void inject_connection(UniqueFd connected_socket);

  /**
   * @brief method to get number of connected clients
   */
  int get_client_count() const;

 private:
  std::jthread m_worker_thread;
  std::atomic<bool> m_is_running{false};

  UniqueFd m_listener_socket;

  std::vector<pollfd> m_monitor_list;
  std::vector<ClientSession> m_clients;

  // Query functions
  UniqueFd accept_new_connection();
  ClientAction handle_client_read(ClientSession& client,
                                  const MessageCallback& callback);

  // Command functions
  void remove_disconnected_clients();
  void rebuild_monitor_list();
};
}  // namespace middleware
