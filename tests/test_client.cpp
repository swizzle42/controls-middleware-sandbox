#include <sys/socket.h>

#include <thread>

#include "catch2/catch_test_macros.hpp"
#include "client/client.h"
#include "common/unique_fd.h"
#include "helper_messages.h"

using namespace middleware;

TEST_CASE("Client can send messages", "[client][network]") {
  int fds[2];
  REQUIRE(socketpair(AF_UNIX, SOCK_STREAM, 0, fds) == 0);

  UniqueFd mock_server(fds[0]);
  UniqueFd mock_client(fds[1]);

  uint8_t scratchpad[1024];

  Client client(std::move(mock_client));

  SECTION("Client can send a valid message") {
    flatbuffers::FlatBufferBuilder builder = generate_telemetry_builder();
    client.send_packet(builder.GetBufferSpan(), msg_type_enum::TELEMETRY, 1);

    std::this_thread::sleep_for(std::chrono::microseconds(50));

    ssize_t bytes_read =
        recv(mock_server.get(), scratchpad, sizeof(scratchpad), 0);

    ssize_t total_tx_size = builder.GetSize() + sizeof(message_header);
    REQUIRE(bytes_read == total_tx_size);

    const message_header* header =
        reinterpret_cast<message_header*>(scratchpad);

    auto header_magic = ntohs(header->magic);
    auto header_payload_len = ntohl(header->payload_length);
    REQUIRE(header_magic == magic_val);

    flatbuffers::Verifier verifier(scratchpad + sizeof(message_header),
                                   header_payload_len);

    REQUIRE(VerifyMessageBuffer(verifier));
  }
}

TEST_CASE("Client can receive messages", "[client][network]") {
  int fds[2];
  REQUIRE(socketpair(AF_UNIX, SOCK_STREAM, 0, fds) == 0);

  UniqueFd mock_server(fds[0]);
  UniqueFd mock_client(fds[1]);

  Client client(std::move(mock_client));

  std::atomic<int> callback_count{0};

  auto callback = [&callback_count](const Message&) { callback_count++; };

  client.start_receiving(callback);

  SECTION("Client can receive a valid message") {
    std::vector<uint8_t> payload = generate_valid_network_stream(2);

    ssize_t bytes_written =
        send(mock_server.get(), payload.data(), payload.size(), 0);
    REQUIRE((size_t)bytes_written == payload.size());

    std::this_thread::sleep_for(std::chrono::milliseconds(50));

    REQUIRE(callback_count == 2);
  }
}

TEST_CASE("Client can send and receive simultaneously", "[client][network]") {
  int fds[2];
  REQUIRE(socketpair(AF_UNIX, SOCK_STREAM, 0, fds) == 0);

  UniqueFd mock_server(fds[0]);
  UniqueFd mock_client(fds[1]);

  uint8_t scratchpad[1024];

  Client client(std::move(mock_client));

  std::atomic<int> callback_count{0};
  auto callback = [&callback_count](const Message&) { callback_count++; };

  client.start_receiving(callback);

  // Payload representing a telemetry message the client will send
  flatbuffers::FlatBufferBuilder builder = generate_telemetry_builder();

  // Payload representing commands the server will send down to the client
  std::vector<uint8_t> payload = generate_valid_network_stream();

  // server tx -> client rx
  ssize_t bytes_sent_by_server =
      send(mock_server.get(), payload.data(), payload.size(), 0);
  REQUIRE((size_t)bytes_sent_by_server == payload.size());

  // client tx -> server rx
  client.send_packet(builder.GetBufferSpan(), msg_type_enum::TELEMETRY, 1);

  // verify server
  ssize_t bytes_read_by_server =
      recv(mock_server.get(), scratchpad, sizeof(scratchpad), 0);
  ssize_t total_tx_size = builder.GetSize() + sizeof(message_header);
  REQUIRE(bytes_read_by_server == total_tx_size);

  // verify client
  std::this_thread::sleep_for(std::chrono::milliseconds(50));
  REQUIRE(callback_count == 1);
}