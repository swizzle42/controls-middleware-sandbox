#include <atomic>
#include <chrono>
#include <csignal>
#include <iostream>
#include <thread>

#include "common/dispatcher.h"
#include "common/network_utils.h"
#include "message_generated.h"
#include "server.h"
#include "utility/logging.h"

static const char* TAG = "broker";

using namespace middleware;

std::atomic_bool running = true;

void signal_handler(int) { running = false; }

int main() {
  logging::set_level(logging::Level::Debug);
  LOG_INFO(TAG) << "begin initialisation";

  std::signal(SIGINT, signal_handler);
  std::signal(SIGTERM, signal_handler);

  try {
    UniqueFd listener_fd = network::create_tcp_listener("127.0.0.1", 8080);

    Server server(std::move(listener_fd));

    server.start(dispatcher);
    LOG_INFO(TAG) << "sensor server started in the background";

    LOG_INFO(TAG) << "main loop alive, awaiting sensor telemetry...";
    while (running) {
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

    LOG_INFO(TAG) << "shutting down broker server";
    server.stop();

  } catch (std::exception& e) {
    std::cerr << "Fatal server exception: " << e.what() << std::endl;
    return 1;
  }

  return 0;
}