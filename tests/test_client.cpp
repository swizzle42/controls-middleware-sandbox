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

    client.send_packet(builder, msg_type_enum::TELEMETRY, 1);

    std::this_thread::sleep_for(std::chrono::microseconds(50));

    ssize_t bytes_read =
        recv(mock_server.get(), scratchpad, sizeof(scratchpad), 0);

    REQUIRE(bytes_read > 0);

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