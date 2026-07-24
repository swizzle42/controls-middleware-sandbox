#include <fcntl.h>
#include <unistd.h>

#include "catch2/catch_test_macros.hpp"
#include "common/unique_fd.h"

namespace {

bool fd_is_open(int fd) { return fcntl(fd, F_GETFD) != -1; }

int make_real_fd() {
  int fds[2];
  REQUIRE(pipe(fds) == 0);
  close(fds[1]);
  return fds[0];
}

}  // namespace

TEST_CASE("Default-constructed UniqueFd is invalid", "[network]") {
  middleware::UniqueFd fd;
  REQUIRE(fd.get() == -1);
  REQUIRE_FALSE(fd.is_valid());
}

TEST_CASE("UniqueFd constructed with a value owns it", "[netwokr]") {
  int raw = make_real_fd();
  middleware::UniqueFd fd(raw);

  REQUIRE(fd.get() == raw);
  REQUIRE(fd.is_valid());
  REQUIRE(fd_is_open(raw));
}

TEST_CASE("Destructor closes the underlying fd", "[network]") {
  int raw = make_real_fd();
  {
    middleware::UniqueFd fd(raw);
    REQUIRE(fd_is_open(raw));
  }  // fd destructs here
  REQUIRE_FALSE(fd_is_open(raw));
}

TEST_CASE("reset closes the underlying fd and invalidates the UniqueFd object",
          "[network]") {
  int raw = make_real_fd();
  middleware::UniqueFd fd(raw);
  fd.reset();
  REQUIRE(fd.get() == -1);
  REQUIRE_FALSE(fd.is_valid());
  REQUIRE_FALSE(fd_is_open(raw));
}

TEST_CASE("reset on an already-invalid UniqueFd is a no-op", "[network]") {
  middleware::UniqueFd fd;
  fd.reset();  // should not crash or attempt close(-1)
  REQUIRE(fd.get() == -1);
  REQUIRE_FALSE(fd.is_valid());
}

TEST_CASE("move construction transfers ownership", "[network]") {
  int raw = make_real_fd();
  middleware::UniqueFd initial(raw);
  middleware::UniqueFd moved(std::move(initial));

  REQUIRE(moved.get() == raw);
  REQUIRE(moved.is_valid());
  REQUIRE(fd_is_open(raw));

  REQUIRE(initial.get() == -1);
  REQUIRE_FALSE(initial.is_valid());
}

TEST_CASE("move construction leaves source is a default state", "[network]") {
  int raw = make_real_fd();
  middleware::UniqueFd initial(raw);
  middleware::UniqueFd moved(std::move(initial));

  {
    // move the original to temp, initial should have no grasp of raw
    middleware::UniqueFd temp(std::move(initial));
  }

  // raw should remain untouched
  REQUIRE(fd_is_open(raw));
}

TEST_CASE("move assignment transfers ownership", "[network]") {
  int raw_a = make_real_fd();
  int raw_b = make_real_fd();

  middleware::UniqueFd a(raw_a);
  middleware::UniqueFd b(raw_b);

  a = std::move(b);

  REQUIRE(a.get() == raw_b);
  REQUIRE(a.is_valid());
  REQUIRE(fd_is_open(raw_b));

  REQUIRE(b.get() == -1);
  REQUIRE_FALSE(b.is_valid());
  REQUIRE_FALSE(fd_is_open(raw_a));
}

TEST_CASE("move assignment closes the previously-owned fd", "[network]") {
  int raw_a = make_real_fd();
  int raw_b = make_real_fd();

  middleware::UniqueFd a(raw_a);
  middleware::UniqueFd b(raw_b);

  a = std::move(b);

  REQUIRE_FALSE(fd_is_open(raw_a));
}

TEST_CASE("move assignment to self is no-op and doesn't close fd",
          "[network]") {
  int raw = make_real_fd();
  middleware::UniqueFd fd(raw);

  middleware::UniqueFd& ref = fd;
  fd = std::move(ref);

  REQUIRE(fd.get() == raw);
  REQUIRE(fd_is_open(raw));
}

TEST_CASE("destructor after move assignment only closes the fd once",
          "[network]") {
  int raw_a = make_real_fd();
  int raw_b = make_real_fd();

  {
    middleware::UniqueFd a(raw_a);
    {
      middleware::UniqueFd b(raw_b);
      a = std::move(b);
    }  // b destructs here
    // raw_b should be open as a owns it
    REQUIRE(fd_is_open(raw_b));
  }  // a destructs here
  REQUIRE_FALSE(fd_is_open(raw_b));
}