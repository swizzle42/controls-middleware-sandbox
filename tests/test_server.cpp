#include <sys/socket.h>

#include <atomic>
#include <thread>

#include "catch2/catch_test_macros.hpp"
#include "common/unique_fd.h"
#include "helper_messages.h"
#include "server/server.h"

using namespace middleware;

TEST_CASE("Server can accept client connections", "[server][network]") {
    int fds[2];
  REQUIRE(socketpair(AF_UNIX, SOCK_STREAM, 0, fds) == 0);

  UniqueFd mock_client(fds[0]);
  UniqueFd server_side_client(fds[1]);

  int dummy_listener[2];
  socketpair(AF_UNIX, SOCK_STREAM, 0, dummy_listener);
  UniqueFd dummy_listener_fd(dummy_listener[0]);
  close(dummy_listener[1]);

  Server server(std::move(dummy_listener_fd));

  server.inject_connection(std::move(server_side_client));

  REQUIRE(server.get_client_count() == 1);
}

TEST_CASE("Server processes data from a connected client",
          "[server][network]") {
  int fds[2];
  REQUIRE(socketpair(AF_UNIX, SOCK_STREAM, 0, fds) == 0);

  UniqueFd mock_client(fds[0]);
  UniqueFd server_side_client(fds[1]);

  int dummy_listener[2];
  socketpair(AF_UNIX, SOCK_STREAM, 0, dummy_listener);
  UniqueFd dummy_listener_fd(dummy_listener[0]);
  close(dummy_listener[1]);

  Server server(std::move(dummy_listener_fd));

  server.inject_connection(std::move(server_side_client));

  std::atomic<int> callback_count{0};

  std::jthread server_thread([&server, &callback_count](std::stop_token st) {
    server.listen_loop(st,
                       [&callback_count](const Message&) { callback_count++; });
  });

  SECTION("Valid telemetry fires callback") {
    std::vector<uint8_t> payload = generate_valid_network_stream(3);

    ssize_t bytes_written =
        send(mock_client.get(), payload.data(), payload.size(), 0);
    REQUIRE((size_t)bytes_written == payload.size());

    std::this_thread::sleep_for(std::chrono::milliseconds(50));

    REQUIRE(callback_count == 3);
  }

  SECTION("Client disconnect is handled cleanly") {
    REQUIRE(server.get_client_count() == 1);
    mock_client.reset();
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    REQUIRE(server.get_client_count() == 0);
  }

  SECTION("Protocol violation leads to client being dropped") {
    std::vector<uint8_t> payload = generate_valid_network_stream(1);
    message_header* bad_header =
        reinterpret_cast<message_header*>(payload.data());
    bad_header->magic = htons(0x0000);

    REQUIRE(server.get_client_count() == 1);

    ssize_t bytes_written =
        send(mock_client.get(), payload.data(), payload.size(), 0);
    REQUIRE((size_t)bytes_written == payload.size());

    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    REQUIRE(callback_count == 0);

    REQUIRE(server.get_client_count() == 0);
  }

  server_thread.request_stop();
}