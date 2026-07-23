#include "server.h"

#include <sys/socket.h>

#include <algorithm>

#include "common/message_parser.h"
#include "utility/logging.h"

static const char* TAG = "server";

namespace middleware {

Server::Server(UniqueFd listener_socket)
    : m_listener_socket(std::move(listener_socket)) {
  if (!m_listener_socket.is_valid()) {
    throw std::invalid_argument("Server requires a valid listening socket");
  }

  LOG_DEBUG(TAG) << "Server initialised";
}

Server::~Server() { stop(); }

void Server::start(MessageCallback callback) {
  m_worker_thread = std::jthread(&Server::listen_loop, this, callback);
  m_is_running = true;
}

void Server::stop() {
  if (m_worker_thread.joinable()) m_worker_thread.request_stop();
}

void Server::listen_loop(std::stop_token stop_token, MessageCallback callback) {
  rebuild_monitor_list();

  while (!stop_token.stop_requested()) {
    int ready = poll(m_monitor_list.data(), m_monitor_list.size(), 100);

    // handle errors in poll
    if (ready < 0) {
      if (errno == EINTR) continue;
      throw std::runtime_error("Poll failed");
    }

    // no events? loop again
    if (ready == 0) continue;

    bool client_disconnected = false;

    for (size_t i = 0; i < m_monitor_list.size(); ++i) {
      auto& slot = m_monitor_list[i];
      if (slot.revents == 0) continue;  // no events? continue to the next slot

      if (i == 0) {
        // handle event on the listener socket
        UniqueFd new_client = accept_new_connection();
        if (new_client.is_valid()) {
          m_clients.emplace_back(std::move(new_client));
          rebuild_monitor_list();
        }
      } else {
        // handle event on the client socket
        ClientSession& client = m_clients[i - 1];

        if (handle_client_read(client, callback) == ClientAction::Disconnect) {
          client.socket.reset();
          client_disconnected = true;
        }
      }
    }

    if (client_disconnected) {
      remove_disconnected_clients();
      rebuild_monitor_list();
    }
  }
}

void Server::inject_connection(UniqueFd connected_socket) {
  m_clients.emplace_back(std::move(connected_socket));
  rebuild_monitor_list();
}

UniqueFd Server::accept_new_connection() {
  int new_client_raw =
      accept4(m_listener_socket.get(), nullptr, nullptr, SOCK_NONBLOCK);
  return UniqueFd(new_client_raw);
}

ClientAction Server::handle_client_read(ClientSession& client,
                                        const MessageCallback& callback) {
  uint8_t scratchpad[1024];
  ssize_t bytes_read =
      recv(client.socket.get(), scratchpad, sizeof(scratchpad), 0);

  // recv error or client disconnected
  if (bytes_read <= 0) {
    if (bytes_read < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
      return ClientAction::KeepAlive;
    }
    LOG_INFO(TAG) << "Client disconnected";
    return ClientAction::Disconnect;
  }

  // append new data to the client's buffer
  client.rx_buffer.insert(client.rx_buffer.end(), scratchpad,
                          scratchpad + bytes_read);

  // delegate to the parser
  MessageParser parser;
  if (parser.process_data(client.rx_buffer, callback) ==
      MessageParser::Result::ProtocolViolation) {
    LOG_WARN(TAG) << "Dropping client due to protocol violation";
    return ClientAction::Disconnect;
  }

  return ClientAction::KeepAlive;
}

void Server::remove_disconnected_clients() {
  // erase clients whose sockets are closed
  m_clients.erase(std::remove_if(m_clients.begin(), m_clients.end(),
                                 [](const ClientSession& c) {
                                   return !c.socket.is_valid();
                                 }),
                  m_clients.end());
}

void Server::rebuild_monitor_list() {
  m_monitor_list.clear();

  // add listener socket as first pollfd
  m_monitor_list.push_back({m_listener_socket.get(), POLLIN, 0});

  // add all connected clients
  for (const auto& client : m_clients) {
    m_monitor_list.push_back({client.socket.get(), POLLIN, 0});
  }
}

int Server::get_client_count() const {
  return m_clients.size();
}

}  // namespace middleware
