// An Uno in simavr, for the tests: its pins, its analog inputs, and the serial line as the computer's BoardPort, so
// that the computer's side talks to the built program as to a board. Time is the chip's: nothing waits for a clock.
#pragma once
#include <cstdint>
#include <deque>
#include <functional>
#include <string>
#include <vector>

#include "paperboat/boards/board_link.hpp"

struct avr_t;
struct avr_irq_t;

namespace sim {

constexpr std::uint64_t HZ = 16'000'000;

struct Edge {
  std::uint64_t cycle;
  bool high;
};

class Board final : public paperboat::core::BoardPort {
 public:
  Board();
  ~Board() override;
  Board(const Board&) = delete;

  void load(const std::string& elf);         // the program, started as from power-on
  void load_hex(const std::string& hex);     // bytes into flash, where the file says (a bootloader)
  void boot_at(std::uint32_t address);       // where a reset starts
  void reset();                              // the reset line, as opening the port pulls it: RAM stays
  std::uint64_t cycle() const;
  double ms() const { return static_cast<double>(cycle()) * 1000.0 / HZ; }
  void run_until(std::uint64_t cycle);
  void run_ms(double ms) { run_until(cycle() + static_cast<std::uint64_t>(ms * HZ / 1000.0)); }
  bool crashed() const;

  // the line
  int read(std::uint8_t* to, int n, std::chrono::milliseconds wait) override;
  bool write(const std::uint8_t* data, int n) override;
  std::chrono::steady_clock::time_point now() override;

  // pins 0 to 13 and 14 to 19 (A0 to A5)
  bool level(int pin) const;
  bool is_output(int pin) const;
  void drive(int pin, bool high);                        // from outside
  void volts(int channel, double v);                     // on A<channel>
  std::vector<Edge>& watch(int pin);                     // records its changes from now on
  void after(std::uint64_t cycles, std::function<void()> what);  // once, at that time
  void on_change(int pin, std::function<void(bool)> what);

 private:
  struct Pin {
    avr_irq_t* irq = nullptr;
    bool level = false, record = false;
    std::vector<Edge> edges;
    std::vector<std::function<void(bool)>> then;
  };
  struct Later {
    std::uint64_t at;
    std::function<void()> what;
  };
  struct Outside {  // the pins of a port something outside drives, and how
    std::uint8_t mask = 0, value = 0;
  };
  void attach();
  void feed();

  avr_t* avr_ = nullptr;
  Pin pins_[20];
  std::deque<std::uint8_t> from_board_, to_board_;
  std::uint64_t next_byte_ = 0;
  std::vector<Later> later_;
  Outside outside_[3];  // ports B, C and D
};

}  // namespace sim
