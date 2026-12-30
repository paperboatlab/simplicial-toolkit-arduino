#include "sim_board.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

extern "C" {
#include "avr_adc.h"
#include "avr_ioport.h"
#include "avr_uart.h"
#include "sim_avr.h"
#include "sim_elf.h"
#include "sim_hex.h"
#include "sim_io.h"
}

namespace sim {

namespace {

char port_of(int pin) { return pin < 8 ? 'D' : pin < 14 ? 'B' : 'C'; }
int bit_of(int pin) { return pin < 8 ? pin : pin < 14 ? pin - 8 : pin - 14; }
// PINx in data space; DDRx follows it
int pin_address(int pin) { return pin < 8 ? 0x29 : pin < 14 ? 0x23 : 0x26; }

void quiet(avr_t*, const int, const char*, va_list) {}

}  // namespace

Board::Board() {
  avr_global_logger_set(quiet);
  avr_ = avr_make_mcu_by_name("atmega328p");
  if (!avr_) throw std::runtime_error("simavr has no atmega328p");
  avr_init(avr_);
  avr_->frequency = HZ;
  avr_->vcc = avr_->avcc = 5000;
  avr_->aref = 5000;
  attach();
}

Board::~Board() {
  avr_terminate(avr_);
  std::free(avr_);
}

void Board::attach() {
  std::uint32_t flags = 0;
  avr_ioctl(avr_, AVR_IOCTL_UART_GET_FLAGS('0'), &flags);
  flags &= ~(AVR_UART_FLAG_STDIO | AVR_UART_FLAG_POLL_SLEEP);
  avr_ioctl(avr_, AVR_IOCTL_UART_SET_FLAGS('0'), &flags);
  avr_irq_register_notify(
      avr_io_getirq(avr_, AVR_IOCTL_UART_GETIRQ('0'), UART_IRQ_OUTPUT),
      [](avr_irq_t*, std::uint32_t value, void* self) {
        static_cast<Board*>(self)->from_board_.push_back(static_cast<std::uint8_t>(value));
      },
      this);
  for (int i = 0; i < 20; ++i) {
    Pin& p = pins_[i];
    p.irq = avr_io_getirq(avr_, AVR_IOCTL_IOPORT_GETIRQ(port_of(i)), bit_of(i));
  }
  // one notify per pin, told which it is by the address of its record
  for (Pin& p : pins_) {
    struct Told {
      Board* board;
      Pin* pin;
    };
    avr_irq_register_notify(
        p.irq,
        [](avr_irq_t*, std::uint32_t value, void* told) {
          auto* t = static_cast<Told*>(told);
          const bool high = value & 1;
          if (high == t->pin->level) return;
          t->pin->level = high;
          if (t->pin->record) t->pin->edges.push_back({t->board->cycle(), high});
          for (auto& f : t->pin->then) f(high);
        },
        new Told{this, &p});  // lives as long as the chip's interrupt lines do: the test's process
  }
}

void Board::load(const std::string& elf) {
  elf_firmware_t firmware{};
  if (elf_read_firmware(elf.c_str(), &firmware) != 0) throw std::runtime_error("cannot read " + elf);
  firmware.frequency = HZ;
  std::strcpy(firmware.mmcu, "atmega328p");
  avr_load_firmware(avr_, &firmware);
}

void Board::load_hex(const std::string& hex) {
  std::uint32_t size = 0, start = 0;
  std::uint8_t* const bytes = read_ihex_file(hex.c_str(), &size, &start);
  if (!bytes || start + size > avr_->flashend + 1) throw std::runtime_error("cannot read " + hex);
  std::memcpy(avr_->flash + start, bytes, size);
  std::free(bytes);
}

void Board::boot_at(std::uint32_t address) {
  avr_->reset_pc = avr_->pc = address;
  avr_->codeend = avr_->flashend;
}

void Board::reset() {
  avr_reset(avr_);
  avr_regbit_set(avr_, avr_->reset_flags.extrf);
  to_board_.clear();
  from_board_.clear();
  next_byte_ = 0;  // the emulator's count of cycles starts again
  for (Pin& p : pins_) p.level = false;
}

std::uint64_t Board::cycle() const { return avr_->cycle; }
bool Board::crashed() const { return avr_->state == cpu_Crashed || avr_->state == cpu_Done; }

void Board::feed() {
  if (to_board_.empty() || avr_->cycle < next_byte_) return;
  avr_raise_irq(avr_io_getirq(avr_, AVR_IOCTL_UART_GETIRQ('0'), UART_IRQ_INPUT), to_board_.front());
  to_board_.pop_front();
  // Ten bits at the speed the chip is set to (UBRR0, and U2X0 in UCSR0A): faster and its buffer would overflow.
  const std::uint32_t divider = avr_->data[0xC4] | (avr_->data[0xC5] << 8);
  next_byte_ = avr_->cycle + 10 * (avr_->data[0xC0] & 2 ? 8 : 16) * (divider + 1);
}

void Board::run_until(std::uint64_t until) {
  while (avr_->cycle < until && !crashed()) {
    feed();
    while (!later_.empty() && later_.front().at <= avr_->cycle) {
      auto what = std::move(later_.front().what);
      later_.erase(later_.begin());
      what();
    }
    avr_run(avr_);
  }
}

int Board::read(std::uint8_t* to, int n, std::chrono::milliseconds wait) {
  const std::uint64_t until = cycle() + static_cast<std::uint64_t>(wait.count()) * HZ / 1000;
  while (from_board_.empty() && cycle() < until && !crashed()) run_until(std::min(until, cycle() + HZ / 10000));
  if (crashed()) return -1;
  if (!from_board_.empty()) run_until(cycle() + HZ / 10000);  // and what follows in the next 0.1 ms
  int got = 0;
  while (got < n && !from_board_.empty()) to[got++] = from_board_.front(), from_board_.pop_front();
  return got;
}

bool Board::write(const std::uint8_t* data, int n) {
  to_board_.insert(to_board_.end(), data, data + n);
  return true;
}

std::chrono::steady_clock::time_point Board::now() {
  return std::chrono::steady_clock::time_point(std::chrono::nanoseconds(cycle() * 125 / 2));
}

bool Board::level(int pin) const { return pins_[pin].level; }
bool Board::is_output(int pin) const { return avr_->data[pin_address(pin) + 1] & (1 << bit_of(pin)); }
void Board::drive(int pin, bool high) {
  // Outside wins over the chip's pull-up, as on a board, also when simavr works a port's pins out again, which each edge
  // of a PWM pin on it makes it do: else an encoder on that port loses counts here.
  const char port = port_of(pin);
  Outside& o = outside_[port - 'B'];
  o.mask |= static_cast<std::uint8_t>(1 << bit_of(pin));
  o.value = static_cast<std::uint8_t>((o.value & ~(1 << bit_of(pin))) | (high << bit_of(pin)));
  avr_ioport_external_t external{};
  external.name = static_cast<unsigned long>(port);
  external.mask = o.mask;
  external.value = o.value;
  avr_ioctl(avr_, AVR_IOCTL_IOPORT_SET_EXTERNAL(port), &external);
  avr_raise_irq(pins_[pin].irq, high ? 1 : 0);
}
void Board::volts(int channel, double v) {
  avr_raise_irq(avr_io_getirq(avr_, AVR_IOCTL_ADC_GETIRQ, ADC_IRQ_ADC0 + channel), static_cast<std::uint32_t>(v * 1000.0 + 0.5));
}
std::vector<Edge>& Board::watch(int pin) {
  pins_[pin].record = true;
  pins_[pin].edges.clear();
  return pins_[pin].edges;
}
void Board::on_change(int pin, std::function<void(bool)> what) { pins_[pin].then.push_back(std::move(what)); }
void Board::after(std::uint64_t cycles, std::function<void()> what) {
  const std::uint64_t at = cycle() + cycles;
  auto where = std::find_if(later_.begin(), later_.end(), [&](const Later& l) { return l.at > at; });
  later_.insert(where, Later{at, std::move(what)});
}

}  // namespace sim
