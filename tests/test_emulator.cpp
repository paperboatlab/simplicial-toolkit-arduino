// The emulator as Simplicial starts it: test_emulator <emulator> <programs folder>. Its serial port is a terminal of
// ours, the program on it is the motor example, and its time is the computer's.
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>  // posix_openpt
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

#include <chrono>
#include <cstdint>
#include <string>
#include <thread>

#include "check.h"
#include "paperboat/boards/board_link.hpp"

using namespace paperboat::core;
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

namespace {

// This computer's end of a terminal, as Simplicial holds it.
struct Terminal final : BoardPort {
  int fd, other = -1;
  std::string path;
  Terminal() : fd(::posix_openpt(O_RDWR | O_NOCTTY)) {
    if (fd < 0 || ::grantpt(fd) || ::unlockpt(fd) || !::ptsname(fd)) return;
    path = ::ptsname(fd);
    other = ::open(path.c_str(), O_RDWR | O_NOCTTY);
    termios t{};
    if (other >= 0 && !::tcgetattr(other, &t)) ::cfmakeraw(&t), ::tcsetattr(other, TCSANOW, &t);
    ::fcntl(fd, F_SETFD, FD_CLOEXEC);
    ::fcntl(other, F_SETFD, FD_CLOEXEC);
    ::fcntl(fd, F_SETFL, O_NONBLOCK);
  }
  ~Terminal() override { close(); }
  void close() {
    if (fd >= 0) ::close(fd), ::close(other);
    fd = other = -1;
  }
  int read(std::uint8_t* to, int n, std::chrono::milliseconds wait) override {
    pollfd p{fd, POLLIN, 0};
    if (::poll(&p, 1, static_cast<int>(wait.count())) <= 0) return 0;
    const auto got = ::read(fd, to, static_cast<std::size_t>(n));
    return got > 0 ? static_cast<int>(got) : got < 0 && errno == EAGAIN ? 0 : -1;
  }
  bool write(const std::uint8_t* data, int n) override { return ::write(fd, data, static_cast<std::size_t>(n)) == n; }
};

pid_t start(const std::string& emulator, const std::string& program, const std::string& line) {
  const pid_t pid = ::fork();
  if (pid == 0) {
    ::execl(emulator.c_str(), emulator.c_str(), program.c_str(), line.c_str(), static_cast<char*>(nullptr));
    ::_exit(127);
  }
  return pid;
}

// The code it ended with within 5 s; -1: it didn't, and is killed.
int ended(pid_t pid) {
  for (int i = 0; i < 500; ++i) {
    int status = 0;
    if (::waitpid(pid, &status, WNOHANG) == pid) return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    std::this_thread::sleep_for(10ms);
  }
  ::kill(pid, SIGKILL);
  ::waitpid(pid, nullptr, 0);
  return -1;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  const std::string emulator = argv[1], programs = argv[2];

  {
    Terminal line;
    CHECK(line.other >= 0);
    const pid_t pid = start(emulator, programs + "/motor_speed/program.hex", line.path);
    BoardLink link(line);
    bool hello = false;
    std::uint32_t first = 0, last = 0;
    int frames = 0, stopped = 0;
    link.on_hello = [&](const BoardHello& h) { hello = h.version == sbp::VERSION; };
    link.on_signals = [&](const BoardSignals& s) {
      if (!frames++) first = s.step;
      last = s.step;
    };
    link.on_stopped = [&](const BoardStopped&) { ++stopped; };
    const auto until = [&](const auto& done, Clock::duration most) {
      for (const auto from = Clock::now(); !done() && Clock::now() - from < most;)
        if (!link.poll(10ms)) return false;
      return done();
    };
    CHECK(until([&] { return hello; }, 10s));
    link.go(1);
    CHECK(until([&] { return frames > 0; }, 10s));
    const auto from = Clock::now();
    until([] { return false; }, 2s);
    const double real = std::chrono::duration<double>(Clock::now() - from).count();
    // the motor's steps are 10 ms: as many as the time that went by, and no more. A busy computer may run it slow.
    const double steps = static_cast<double>(last - first);
    CHECK(steps > 0.25 * real / 0.01);
    CHECK(steps < 1.1 * real / 0.01);
    link.stop();
    CHECK(until([&] { return stopped > 0; }, 5s));
    line.close();  // it ends when no one holds the other end
    CHECK(ended(pid) == 0);
  }

  {
    Terminal line;
    CHECK(ended(start(emulator, programs + "/motor_speed/program.elf", line.path)) == 1);  // no Intel HEX
  }

  if (failures) return 1;
  std::puts("the emulator: passed");
}
