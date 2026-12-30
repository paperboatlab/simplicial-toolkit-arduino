// An Arduino Uno in simavr, for running a flow with no board: avr-emulator <program.hex> <line>. The chip runs the program
// at its own speed by the computer's clock, and its serial port is <line>, a terminal that whoever started this holds the
// other end of. It ends when that end is closed.
// GPL-3.0-only (tools/toolchain/LICENSE): it is linked with simavr, which is GPL.
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <fstream>
#include <string>
#include <vector>

extern "C" {
#include "avr_uart.h"
#include "sim_avr.h"
#include "sim_io.h"
}

namespace {

constexpr std::uint64_t HZ = 16'000'000;

// Puts an Intel HEX file, as avr-objcopy writes it, into `flash`. False: it is no program of a chip of this size.
// (simavr's own reader brings its ELF reader with it, and so a library that not every computer has.)
bool load(const char* path, std::uint8_t* flash, std::uint32_t size) {
  std::ifstream in(path);
  std::uint32_t base = 0;
  bool any = false;
  for (std::string text; std::getline(in, text);) {
    while (!text.empty() && (text.back() == '\r' || text.back() == ' ')) text.pop_back();
    if (text.empty()) continue;
    if (text[0] != ':' || text.size() % 2 == 0) return false;
    std::vector<std::uint8_t> b((text.size() - 1) / 2);
    unsigned sum = 0;
    for (std::size_t i = 0; i < b.size(); ++i) {
      const char* two = text.data() + 1 + 2 * i;
      if (std::from_chars(two, two + 2, b[i], 16).ptr != two + 2) return false;
      sum += b[i];
    }
    // the length, two bytes of address, the kind of record, the bytes and the check, which brings the sum to 0
    if (b.size() < 5 || b.size() != b[0] + 5U || sum % 256) return false;
    const std::uint32_t at = base + (b[1] << 8 | b[2]);
    if (b[3] == 0) {
      if (at + b[0] > size) return false;
      std::memcpy(flash + at, b.data() + 4, b[0]);
      any = true;
    } else if (b[3] == 1) {
      return any;
    } else if (b[3] == 2 || b[3] == 4) {  // where the addresses that follow count from
      if (b[0] != 2) return false;
      base = static_cast<std::uint32_t>(b[4] << 8 | b[5]) << (b[3] == 2 ? 4 : 16);
    }
  }
  return false;  // cut off: no end record
}

struct Line {
  std::deque<std::uint8_t> to_board;
  std::deque<std::uint8_t> from_board;
  std::uint64_t next_byte = 0;  // the cycle at which the chip can take the next one
};

void quiet(avr_t*, const int, const char*, va_list) {}

// the loop below keeps the chip's time to the computer's: a sleeping chip doesn't wait by itself too
void no_wait(avr_t*, avr_cycle_count_t) {}

void from_chip(avr_irq_t*, std::uint32_t value, void* line) {
  static_cast<Line*>(line)->from_board.push_back(static_cast<std::uint8_t>(value));
}

// One byte to the chip, when it is time: ten bits at the speed it is set to (UBRR0, and U2X0 in UCSR0A). Faster and its
// buffer would overflow.
void feed(avr_t* avr, Line& line) {
  if (line.to_board.empty() || avr->cycle < line.next_byte) return;
  avr_raise_irq(avr_io_getirq(avr, AVR_IOCTL_UART_GETIRQ('0'), UART_IRQ_INPUT), line.to_board.front());
  line.to_board.pop_front();
  const std::uint32_t divider = avr->data[0xC4] | (avr->data[0xC5] << 8);
  line.next_byte = avr->cycle + 10 * (avr->data[0xC0] & 2 ? 8 : 16) * (divider + 1);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) {
    std::fputs("usage: avr-emulator <program.hex> <line>\n", stderr);
    return 2;
  }
  avr_global_logger_set(quiet);
  avr_t* const avr = avr_make_mcu_by_name("atmega328p");
  if (!avr) return 1;
  avr_init(avr);
  avr->frequency = HZ;
  avr->sleep = no_wait;
  avr->vcc = avr->avcc = avr->aref = 5000;

  if (!load(argv[1], avr->flash, avr->flashend + 1)) {
    std::fprintf(stderr, "avr-emulator: %s is no program of this chip\n", argv[1]);
    return 1;
  }
  avr->codeend = avr->flashend;

  const int fd = ::open(argv[2], O_RDWR | O_NOCTTY | O_NONBLOCK);
  if (fd < 0) {
    std::perror(argv[2]);
    return 1;
  }

  Line line;
  std::uint32_t flags = 0;
  avr_ioctl(avr, AVR_IOCTL_UART_GET_FLAGS('0'), &flags);
  flags &= ~(AVR_UART_FLAG_STDIO | AVR_UART_FLAG_POLL_SLEEP);
  avr_ioctl(avr, AVR_IOCTL_UART_SET_FLAGS('0'), &flags);
  avr_irq_register_notify(avr_io_getirq(avr, AVR_IOCTL_UART_GETIRQ('0'), UART_IRQ_OUTPUT), from_chip, &line);

  using Clock = std::chrono::steady_clock;
  const auto begun = Clock::now();
  std::uint8_t bytes[512];
  for (;;) {
    // wait for bytes, at most 1 ms, then run the chip up to where the computer's clock is
    pollfd p{fd, POLLIN, 0};
    ::poll(&p, 1, 1);
    // the other end is closed: no one is left to run for
    if (p.revents & (POLLHUP | POLLERR)) return 0;
    if (p.revents & POLLIN) {
      const auto n = ::read(fd, bytes, sizeof bytes);
      if (n == 0 || (n < 0 && errno != EAGAIN && errno != EINTR)) return 0;
      if (n > 0) line.to_board.insert(line.to_board.end(), bytes, bytes + n);
    }
    const double since = std::chrono::duration<double>(Clock::now() - begun).count();
    // a computer that can't keep up runs the chip slow rather than in one long burst
    const std::uint64_t until = std::min(static_cast<std::uint64_t>(since * HZ), avr->cycle + HZ / 50);
    while (avr->cycle < until) {
      feed(avr, line);
      if (const int state = avr_run(avr); state == cpu_Done || state == cpu_Crashed) {
        std::fprintf(stderr, "avr-emulator: the program stopped the chip\n");
        return 1;
      }
    }
    while (!line.from_board.empty()) {
      std::size_t n = 0;
      while (n < sizeof bytes && n < line.from_board.size()) bytes[n] = line.from_board[n], ++n;
      const auto put = ::write(fd, bytes, n);
      if (put <= 0) break;  // the terminal is full: the rest goes next time
      line.from_board.erase(line.from_board.begin(), line.from_board.begin() + put);
    }
  }
}
