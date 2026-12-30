// LicenseRef-Paperboat-Simplicial-Toolkit-for-Arduino
// Time, the late step, stopping everything, and the line to the computer.
#include <avr/interrupt.h>
#include <string.h>
#include <util/atomic.h>

#include "simplicial.h"
#include "simplicial_board.h"
#include "simplicial_protocol.h"

Timer timer;
Computer computer;

namespace simplicial_board {

volatile uint8_t stopped = sbp::RUNNING;
bool servo_timer;

namespace {

// How long the program has run, kept across a restart of the chip (opening the port restarts an Uno): RAM that
// nothing clears, and its complement so that the noise after power-on isn't taken for a time.
struct Record {
  uint32_t ms, inverted;
};
Record record __attribute__((section(".noinit")));

uint32_t takeRecord() {
  const uint32_t ran = record.ms == ~record.inverted ? record.ms : 0;
  record.ms = 0;
  record.inverted = ~static_cast<uint32_t>(0);
  return ran;
}
const uint32_t ran_before = takeRecord();

// ---- time ------------------------------------------------------------------------------------------------------

volatile uint32_t now_ms;
uint16_t period_ms = 10, in_period;
bool stop_late, started;
volatile bool stepping, pending, running;  // a step is due; a step is between due() and the next due()
volatile uint32_t number, due_number;      // steps counted in periods, the first is 0
uint32_t current;                          // the number of the step that runs
uint32_t step_from;                        // µs, when it was given out
uint16_t longest_us;                       // the longest step since the last signals were sent
volatile uint16_t late_count;

// A model behind the pins (sbp::pinsByte is there): a step takes the values that came over the line.
volatile bool clockless;  // a step as its values come, not at a tick
volatile bool waiting;    // the due step's values aren't here: its number holds
bool fresh;               // values came that no step has taken
uint16_t waited;          // steps that waited for theirs

// ---- the computer ------------------------------------------------------------------------------------------------

// The version of the line this file speaks, which HELLO says. The header's VERSION is not it: Simplicial writes the
// header anew into every build, so that number is the computer's.
const uint8_t LINE = 1;

bool linked, alone, go_heard, hello_wanted;
volatile bool stop_unsent, watching;
volatile uint32_t heard_ms;
uint32_t hello_ms, program_id;
float* const* values;
const float* signals;
uint8_t value_count, signal_count, every_n, countdown;

uint8_t rx[64];
volatile uint8_t rx_head;
uint8_t rx_tail;
uint8_t tx[256];  // two of the longest frames, so the line stays busy; its indices wrap by themselves
volatile uint8_t tx_head, tx_tail;
sbp::Reader<12> reader;  // the computer's longest frame is SET: 7 bytes and the CRC

// A frame written straight into the send ring, which the interrupt sees once send() has moved tx_head. Ask
// room() first.
class Out {
 public:
  explicit Out(uint8_t type) : code_at_(tx_head), at_(static_cast<uint8_t>(tx_head + 1)) { put(type); }
  void put(uint8_t b) {
    crc_ = sbp::crc_add(crc_, b);
    cobs(b);
  }
  void put16(uint16_t v) { put(static_cast<uint8_t>(v)), put(static_cast<uint8_t>(v >> 8)); }
  void put32(uint32_t v) { put16(static_cast<uint16_t>(v)), put16(static_cast<uint16_t>(v >> 16)); }
  void send() {
    const uint16_t crc = crc_;
    cobs(static_cast<uint8_t>(crc)), cobs(static_cast<uint8_t>(crc >> 8));
    tx[code_at_] = code_;
    tx[at_] = 0;
    tx_head = static_cast<uint8_t>(at_ + 1);
    UCSR0B |= _BV(UDRIE0);
  }

 private:
  void cobs(uint8_t b) {
    if (b) tx[at_++] = b, ++code_;
    if (!b || code_ == 0xFF) tx[code_at_] = code_, code_at_ = at_++, code_ = 1;
  }
  uint8_t code_at_, at_, code_ = 1;
  uint16_t crc_ = 0xFFFF;
};

// for a body of n bytes: COBS adds one byte, then two of CRC and the zero
bool room(uint8_t n) { return static_cast<uint8_t>(tx_tail - tx_head - 1) >= n + 4; }

void stopNow(uint8_t why) {  // with interrupts off
  if (stopped) return;
  stopped = why;
  stepping = pending = watching = false;
  outputsOff();
  stop_unsent = linked;
}

inline void tick() {
  const uint32_t now = now_ms + 1;
  now_ms = now;
  record.ms = now;
  record.inverted = ~now;
  if (stepping && !clockless && ++in_period >= period_ms) {
    in_period = 0;
    if (!waiting) {
      ++number;
      if (running || pending) {
        if (late_count != 0xFFFF) ++late_count;
        if (stop_late) stopNow(sbp::LATE);
      }
      due_number = number;
      pending = true;
    }
  }
  if (watching && now - heard_ms > sbp::LOST_MS) stopNow(sbp::LOST);
}

void startSteps() {
  startTimer1();
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    // the first period starts now
    if (servo_timer)
      OCR1A = TCNT1 + 2000, TIFR1 = _BV(OCF1A);
    else
      TCNT1 = 0, TIFR1 = _BV(TOV1);
    number = due_number = 0;
    in_period = 0;
    pending = stepping = true;
  }
}

uint16_t lateSteps() {
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { return late_count; }
  __builtin_unreachable();
}

void sendHello() {
  if (!room(18)) return;
  const uint32_t now = millis();
  Out out(sbp::HELLO);
  out.put(LINE);
  out.put32(program_id);
  out.put32(now);
  out.put32(ran_before);
  out.put(static_cast<uint8_t>((alone ? sbp::FLAG_ALONE : 0) | (stepping ? sbp::FLAG_STEPPING : 0) |
                               (sbp::pinsByte ? sbp::FLAG_PINS : 0)));
  out.put(stopped);
  out.put(value_count);
  out.put(signal_count);
  out.send();
  hello_wanted = false;
  hello_ms = now;
}

void putFloats(Out& out, const float* from, uint8_t count) {
  for (uint8_t i = 0; i < count; ++i) {
    uint32_t bits;
    memcpy(&bits, &from[i], 4);
    out.put32(bits);
  }
}

void sendSignals() {
  if (!room(static_cast<uint8_t>(9 + 4 * signal_count))) return;  // dropped: the line is slower than asked
  Out out(sbp::SIGNALS);
  out.put32(current);
  out.put16(lateSteps());
  out.put16(longest_us);
  longest_us = 0;
  putFloats(out, signals, signal_count);
  out.send();
}

// After a step of a model's program, in place of its signals: what it wrote on the pins, and the signals.
void sendOuts() {
  uint8_t count;
  const float* const written = sbp::pinsWritten(&count);
  if (!room(static_cast<uint8_t>(11 + 4 * (count + signal_count)))) return;  // the computer asks again
  Out out(sbp::OUTS);
  out.put32(current);
  out.put16(lateSteps());
  out.put16(longest_us);
  longest_us = 0;
  out.put16(waited);
  putFloats(out, written, count);
  putFloats(out, signals, signal_count);
  out.send();
}

// Values of the pins came: a new step's, or again those of the step that ran last, whose answer was lost.
void pinsCame(uint8_t got) {
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { heard_ms = now_ms; }
  if (got == sbp::PINS_NEW) fresh = true;
  // before GO each is answered at once, by which the computer times the line
  if (got == sbp::PINS_AGAIN || (!stepping && !stopped)) sendOuts();
}

void sendStopped() {
  if (!room(6)) return;
  Out out(sbp::STOPPED);
  out.put(stopped);
  out.put32(current);
  out.send();
  stop_unsent = false;
}

void hear(const uint8_t* body, uint16_t n) {
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { heard_ms = now_ms; }
  switch (body[0]) {
    case sbp::ASK:
      hello_wanted = true;
      break;
    case sbp::GO:
      if (n != 2) break;
      every_n = body[1];
      countdown = 1;
      go_heard = true;
      if (!alone && !stepping && !stopped) {
        clockless = sbp::pinsByte && sbp::pinsClockless();
        fresh = false;  // the values that timed the line are no step's
        startSteps();
        watching = !sbp::pinsByte;  // with a model no pin is set up: nothing to switch off, and a slow model is no lost computer
      }
      break;
    case sbp::SET:
      if (n != 7) break;
      if (body[2] < value_count) memcpy(values[body[2]], body + 3, 4);  // between two steps: we are in due()
      if (room(2)) {
        Out out(sbp::ACK);
        out.put(body[1]);
        out.send();
      }
      break;
    case sbp::STOP:
      ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { stopNow(sbp::BY_COMPUTER); }
      break;
    default:  // ALIVE: having heard it is enough
      break;
  }
}

void serve() {
  if (!linked) return;
  while (rx_tail != rx_head) {
    const uint8_t b = rx[rx_tail];
    rx_tail = static_cast<uint8_t>((rx_tail + 1) & (sizeof rx - 1));
    if (sbp::pinsByte) {
      if (const uint8_t got = sbp::pinsByte(b)) pinsCame(got);
    }
    if (const uint16_t n = reader.feed(b)) hear(reader.body, n);
  }
  // until the computer says go, say hello again and again: it may have opened the port just now
  if (!alone && !go_heard && millis() - hello_ms >= 100) hello_wanted = true;
  if (hello_wanted) sendHello();
  if (stop_unsent) sendStopped();
}

}  // namespace

// pins.cpp's takes its place in every program that sets a pin up, since that call brings the file in. With a model
// behind the pins the file isn't built, and there is nothing to switch off.
__attribute__((weak)) void outputsOff() {}

uint32_t millis() {
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { return now_ms; }
  __builtin_unreachable();
}

uint32_t micros() {
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    uint32_t ms = now_ms;
    const uint16_t count = TCNT1;  // half microseconds
    if (servo_timer) return ms * 1000 + static_cast<uint16_t>(count - (OCR1A - 2000)) / 2;
    if ((TIFR1 & _BV(TOV1)) && count < 1000) ++ms;  // the tick hasn't been served yet
    return ms * 1000 + count / 2;
  }
  __builtin_unreachable();
}

void startTimer1() {
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    if (servo_timer) {
      if (TIMSK1 & _BV(OCIE1A)) return;
      TCCR1A = 0;  // counts freely, half microseconds; the tick is compare A, the servos' pulses compare B
      TCCR1B = _BV(CS11);
      OCR1A = TCNT1 + 2000;
      TIFR1 = _BV(OCF1A);
      TIMSK1 = static_cast<uint8_t>((TIMSK1 & _BV(OCIE1B)) | _BV(OCIE1A));
    } else {
      if (TIMSK1 == _BV(TOIE1)) return;
      // fast PWM up to ICR1: 1 kHz on pins 9 and 10, and the tick is the overflow. The top is set while the
      // clock stands, then the clock starts.
      TCCR1A = static_cast<uint8_t>((TCCR1A & (_BV(COM1A1) | _BV(COM1B1))) | _BV(WGM11));
      TCCR1B = _BV(WGM13) | _BV(WGM12);
      ICR1 = 1999;
      TCNT1 = 0;
      TIFR1 = _BV(TOV1);
      TIMSK1 = _BV(TOIE1);
      TCCR1B = _BV(WGM13) | _BV(WGM12) | _BV(CS11);
    }
  }
}

}  // namespace simplicial_board

using namespace simplicial_board;

// for the file that stands for the pins: it waits as long as a real reading takes
void sbp::waitMicroseconds(uint16_t us) {
  const uint32_t from = simplicial_board::micros();
  while (simplicial_board::micros() - from < us) {
  }
}

ISR(TIMER1_OVF_vect) { tick(); }

ISR(TIMER1_COMPA_vect) {
  OCR1A += 2000;
  tick();
}

ISR(USART_RX_vect) {
  const uint8_t b = UDR0;
  const uint8_t head = rx_head, after = static_cast<uint8_t>((head + 1) & (sizeof rx - 1));
  if (after == rx_tail) return;  // full: the frame fails its CRC and the computer sends again
  rx[head] = b;
  rx_head = after;
}

ISR(USART_UDRE_vect) {
  const uint8_t tail = tx_tail;
  if (tail == tx_head) {
    UCSR0B &= static_cast<uint8_t>(~_BV(UDRIE0));
    return;
  }
  UDR0 = tx[tail];
  tx_tail = static_cast<uint8_t>(tail + 1);
}

void Timer::every(float dt, bool stop_when_late) {
  const float ms = dt * 1000.0f + 0.5f;
  const uint16_t period = !(ms >= 1.0f) ? 1 : ms >= 60000.0f ? 60000 : static_cast<uint16_t>(ms);
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    period_ms = period;
    stop_late = stop_when_late;
  }
  startTimer1();
}

bool Timer::due() {
  if (!started) {  // setup() is over: a program that runs alone, or has no computer, starts now
    started = true;
    if (!linked || alone) startSteps();
  }
  if (running) {  // the step that due() gave out is over
    running = false;
    const uint32_t took = micros() - step_from;
    if (took > longest_us) longest_us = took < 0xFFFF ? static_cast<uint16_t>(took) : 0xFFFF;
    if (sbp::pinsByte) {
      if (!stopped) sendOuts();
      if (clockless) {  // the next one needs no tick: it is due, and runs as its values come
        ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { due_number = current + 1, pending = true; }
      }
    } else if (every_n && !stopped && --countdown == 0) {
      countdown = every_n;
      sendSignals();
    }
  }
  serve();
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    if (stopped || !pending) return false;
    if (sbp::pinsByte && !fresh) {
      waiting = !clockless;
      return false;
    }
    pending = false;
    running = true;
    current = due_number;
    if (waiting) in_period = 0;  // the next step a period after this late one
  }
  if (sbp::pinsByte) {
    if (waiting && current && waited != 0xFFFF) ++waited;  // step 0 is due at GO, before its values
    waiting = fresh = false;
    sbp::pinsUsed();
  }
  step_from = micros();
  return true;
}

// in milliseconds first, so that the float is the nearest one to number × dt, as the simulation's clock is
float Timer::seconds() const { return static_cast<float>(current * period_ms) / 1000.0f; }

uint16_t Timer::late() const { return lateSteps(); }

void stopAll() {
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { stopNow(sbp::BY_PROGRAM); }
}

void Computer::begin(uint32_t program, float* const* values_, uint8_t n, const float* signals_, uint8_t m, bool alone_) {
  program_id = program;
  values = values_, value_count = n;
  signals = signals_, signal_count = m < sbp::MAX_SIGNALS ? m : sbp::MAX_SIGNALS;
  alone = alone_;
  linked = hello_wanted = true;
  UBRR0 = F_CPU / 16 / sbp::BAUD - 1;
  UCSR0A = 0;
  UCSR0C = _BV(UCSZ01) | _BV(UCSZ00);
  UCSR0B = _BV(RXEN0) | _BV(TXEN0) | _BV(RXCIE0);
}
