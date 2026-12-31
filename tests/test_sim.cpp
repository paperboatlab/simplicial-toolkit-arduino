// The built programs in an emulated Uno, spoken to by the computer's side:
//   test_sim <programs folder>                                   everything but the upload
//   test_sim <programs folder> --written                         the programs Simplicial wrote from the pin blocks
//   test_sim <programs folder> --upload <avrdude> <optiboot.hex>  sending a program through the bootloader
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <numbers>
#include <string>
#include <vector>

#include "paperboat/boards/board_link.hpp"
#include "check.h"
#include "sim_board.h"

extern "C" {
#include "sim_avr.h"
}

using namespace paperboat::core;
using sim::Board;
using std::chrono::milliseconds;

namespace {

std::string programs;
std::string elf(const std::string& name) { return programs + "/" + name + "/program.elf"; }

// a board with a program on it, and what the computer's side heard from it
struct Session {
  Board board;
  BoardLink link{board};
  std::vector<BoardHello> hellos;
  std::vector<BoardSignals> signals;
  std::vector<BoardStopped> stopped;
  std::vector<double> signal_at;  // ms

  explicit Session(const std::string& program) {
    board.load(elf(program));
    link.on_hello = [this](const BoardHello& h) { hellos.push_back(h); };
    link.on_signals = [this](const BoardSignals& s) { signals.push_back(s), signal_at.push_back(board.ms()); };
    link.on_stopped = [this](const BoardStopped& s) { stopped.push_back(s); };
  }
  void poll(double ms) {
    for (const double until = board.ms() + ms; board.ms() < until && !board.crashed();) link.poll(milliseconds(1));
  }
};

bool all_low(Board& board, std::initializer_list<int> pins, double ms) {
  std::vector<std::vector<sim::Edge>*> edges;
  for (int pin : pins) edges.push_back(&board.watch(pin));
  board.run_ms(ms);
  bool low = true;
  for (std::size_t i = 0; i < edges.size(); ++i) low = low && edges[i]->empty() && !board.level(pins.begin()[i]);
  return low;
}

// The share of high time, the period and the high time in µs of the middle period of a pin's: one odd period is
// left out, which the emulator makes when a program writes a timer's register as that timer acts.
struct Wave {
  double duty = 0, period = 0, width = 0;
  int periods = 0;
};
Wave wave(Board& board, int pin, double ms) {
  auto& edges = board.watch(pin);
  board.run_ms(ms);
  std::vector<double> duties, periods, widths;
  std::uint64_t rise = 0, high = 0;
  for (const auto& e : edges) {
    if (!e.high) {
      high = rise ? e.cycle - rise : 0;
      continue;
    }
    if (rise && high) {
      const double period = static_cast<double>(e.cycle - rise);
      duties.push_back(high / period), periods.push_back(period / 16.0), widths.push_back(high / 16.0);
    }
    rise = e.cycle;
    high = 0;
  }
  const auto middle = [](std::vector<double>& v) {
    std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(v.size() / 2), v.end());
    return v[v.size() / 2];
  };
  Wave w;
  w.periods = static_cast<int>(duties.size());
  if (w.periods) w.duty = middle(duties), w.period = middle(periods), w.width = middle(widths);
  return w;
}

void run_mode() {
  Session s("check_run");
  s.poll(350);
  CHECK(!s.hellos.empty());
  if (s.hellos.empty()) return;
  CHECK(s.hellos.size() >= 3);  // again and again until it hears go
  const BoardHello& h = s.hellos.front();
  CHECK(h.version == sbp::VERSION && h.program == 0x52554e31 && h.values == 1 && h.signals == 7);
  CHECK(!h.alone && !h.stepping && h.why == sbp::RUNNING && h.ran_before_ms == 0);
  CHECK(s.signals.empty());
  CHECK(all_low(s.board, {3, 5, 6, 8, 9, 10, 11, 13}, 20));

  s.link.go(1);
  s.poll(200);
  CHECK(s.signals.size() >= 90);
  if (s.signals.size() < 90) return;
  for (std::size_t i = 0; i < s.signals.size(); ++i) {
    CHECK(s.signals[i].step == i);
    // the board's clock is the simulation's: the step's number times DT, as the nearest float
    CHECK(s.signals[i].values[0] == static_cast<float>(i * 2) / 1000.0f);
    CHECK(s.signals[i].late == 0);
  }
  CHECK_NEAR((s.signal_at.back() - s.signal_at.front()) / (s.signals.size() - 1), 2.0, 0.02);
  CHECK(s.board.level(13) && s.board.level(8));
  CHECK(s.signals.back().step_us > 50 && s.signals.back().step_us < 600);
  for (const int pin : {3, 5, 6, 11}) {
    const Wave w = wave(s.board, pin, 50);
    CHECK_NEAR(w.duty, 0.5, 0.001);
    CHECK_NEAR(w.period, 1024.0, 0.5);
  }
  for (const int pin : {9, 10}) {
    const Wave w = wave(s.board, pin, 50);
    CHECK_NEAR(w.duty, 0.5, 0.001);
    CHECK_NEAR(w.period, 1000.0, 0.5);
  }

  s.signals.clear();
  s.link.set(0, 3000.0f);  // 3 ms more in every step of 2 ms
  s.poll(200);
  CHECK(s.link.settled());
  CHECK(!s.signals.empty() && s.signals.back().late > 20);
  CHECK(!s.signals.empty() && s.signals.back().step_us > 3000 && s.signals.back().step_us < 3900);
  CHECK(s.stopped.empty());

  s.link.stop();
  s.poll(50);
  CHECK(s.stopped.size() == 1 && s.stopped.front().why == sbp::BY_COMPUTER);
  CHECK(all_low(s.board, {3, 5, 6, 8, 9, 10, 11, 13}, 20));
}

void stops_itself() {
  Session s("check_run");
  s.poll(50);
  s.link.go(1);
  s.poll(50);
  CHECK(s.stopped.empty() && s.board.level(13));
  s.link.set(0, -1.0f);
  s.poll(50);
  CHECK(s.stopped.size() == 1 && s.stopped.front().why == sbp::BY_PROGRAM);
  CHECK(all_low(s.board, {3, 5, 6, 8, 9, 10, 11, 13}, 20));
}

void late_stops() {
  Session s("check_run_stop");
  s.poll(50);
  s.link.go(1);
  s.poll(100);
  CHECK(s.stopped.empty());
  s.link.set(0, 3000.0f);
  s.poll(50);
  CHECK(s.stopped.size() == 1 && s.stopped.front().why == sbp::LATE);
  CHECK(all_low(s.board, {3, 5, 6, 8, 9, 10, 11, 13}, 20));
}

void silent_computer() {
  Session s("check_run");
  s.poll(50);
  s.link.go(1);
  s.poll(300);
  auto& light = s.board.watch(13);
  const double silent_from = s.board.ms();
  s.board.run_ms(700);  // nobody calls the link: no alive is sent
  CHECK(!light.empty() && !light.back().high);
  if (!light.empty()) {
    const double after = static_cast<double>(light.back().cycle) / 16000.0 - silent_from;
    CHECK(after > 0.0 && after <= sbp::LOST_MS + 1.0);
    CHECK(after >= sbp::LOST_MS - sbp::ALIVE_EVERY_MS - 2.0);
    std::printf("lost computer: outputs off %.0f ms after the line fell silent\n", after);
  }
  s.poll(20);
  CHECK(s.stopped.size() == 1 && s.stopped.front().why == sbp::LOST);
  CHECK(all_low(s.board, {3, 5, 6, 8, 9, 10, 11, 13}, 20));
}

void restarts() {
  Session s("check_run");
  s.poll(30);
  s.link.go(1);
  s.poll(500);
  s.hellos.clear();
  s.board.reset();
  s.poll(150);
  CHECK(!s.hellos.empty());
  if (s.hellos.empty()) return;
  CHECK_NEAR(s.hellos.front().ran_before_ms, 530, 5);
  CHECK(s.hellos.front().ran_ms < 5);
}

void noise() {
  Session s("check_run");
  s.poll(30);
  const std::uint8_t junk[] = {0x00, 0xFF, 0x13, 0x00, 0x00, 0x42, 0x42, 0x42};
  s.board.write(junk, sizeof junk);
  for (int i = 0; i < 40; ++i) s.board.write(junk + 5, 3);  // longer than any frame of the computer's
  s.poll(5);
  const std::uint8_t end = 0;
  s.board.write(&end, 1);
  s.link.go(1);
  s.poll(100);
  CHECK(!s.signals.empty() && s.signals.front().step == 0);
  const float before = s.signals.back().values[2];
  const std::uint8_t cut[] = {0x07, sbp::SET, 1, 0, 0};  // half a frame, then a whole one
  s.board.write(cut, sizeof cut);
  s.poll(2);
  s.board.write(&end, 1);
  s.link.set(0, 3000.0f);
  s.poll(300);
  CHECK(s.link.settled());
  CHECK(s.signals.back().values[2] > before);
}

void alone() {
  Session s("blink_alone");
  auto& light = s.board.watch(13);
  s.board.run_ms(2600);  // nobody says anything
  CHECK(light.size() >= 5);
  if (light.size() >= 5) CHECK_NEAR((light[3].cycle - light[1].cycle) / 16000.0, 1000.0, 2.0);
  s.poll(20);
  s.link.go(2);
  s.poll(500);
  CHECK(!s.signals.empty() && s.signals.front().values[0] > 2.5f);
  if (s.signals.size() > 2) CHECK(s.signals[1].step - s.signals[0].step == 2);
  const std::size_t edges = light.size();
  s.board.run_ms(1500);  // the computer goes away: the program goes on
  CHECK(light.size() >= edges + 2);
  s.poll(20);
  s.link.stop();
  s.poll(50);
  CHECK(!s.stopped.empty() && s.stopped.front().why == sbp::BY_COMPUTER);
  CHECK(all_low(s.board, {13}, 1200));
}

std::vector<float> first_signals(const std::string& program, double setup_ms) {
  Session s(program);
  s.poll(setup_ms);
  s.link.go(1);
  s.poll(100);
  CHECK(!s.signals.empty());
  return s.signals.empty() ? std::vector<float>(32, -1.0f) : s.signals.front().values;
}

void input_blocks() {
  const auto v = first_signals("check_inputs", 800);
  const double pi = std::numbers::pi;
  CHECK(v[0] == 1 && v[1] == 0 && v[2] == 1);  // pull-up, driven low and high
  // v[3] and v[4], analog readings of a pin the chip drives, only a board gives: simavr's ADC sees what comes from
  // outside (analog inputs are tried in outside())
  CHECK(v[5] == 3);
  CHECK_NEAR(v[6], 2 * pi, 1e-5);
  CHECK_NEAR(v[7], 1.5 * pi, 1e-5);
  CHECK_NEAR(v[8], -5 * pi, 1e-4);
  std::printf("encoder edge: %.1f cycles\n", v[9]);
  for (int i = 0; i < 4; ++i) {
    std::printf("echo of %.0f us read as %.1f us\n", v[10 + i], v[14 + i] / 0.0001715);
    // the pulse the program made is timed from outside it, with any tick that lands there: up to 40 us more
    CHECK_NEAR(v[14 + i] / 0.0001715, v[10 + i], 40.0);
  }
}

void pwm_block() {
  const auto v = first_signals("check_pwm", 3000);
  for (int i = 0; i < 6; ++i) {
    CHECK_NEAR(v[3 * i], 0.25, 0.003);
    CHECK_NEAR(v[3 * i + 1], 0.75, 0.003);
    CHECK_NEAR(v[3 * i + 2], i == 3 || i == 4 ? 1000.0 : 1024.0, 0.5);
  }
  CHECK(v[18] == 63 && v[19] == 63);
}

void servo_block() {
  const auto v = first_signals("check_servo", 2000);
  CHECK_NEAR(v[0], 544, 4);
  CHECK_NEAR(v[1], 1472, 4);
  CHECK_NEAR(v[2], 2400, 4);
  CHECK_NEAR(v[3], 20000, 2);
  CHECK_NEAR(v[4], 1472, 4);
  CHECK(v[5] == 0);
  CHECK_NEAR(v[6], 0.5, 0.003);

  // a stop ends the pulses: without that a servo would go on being driven
  Session s("check_servo");
  s.poll(2000);
  s.link.go(1);
  s.poll(100);
  auto& pulses = s.board.watch(9);
  s.board.run_ms(60);
  CHECK(!pulses.empty());
  s.link.stop();
  s.poll(50);
  CHECK(s.stopped.size() == 1 && s.stopped.front().why == sbp::BY_COMPUTER);
  CHECK(all_low(s.board, {6, 9}, 100));  // five of a servo's periods
}

// Quadrature on pin 2 and pin `b` as a turning encoder gives it, one change every `cycles`, while it is told to
struct Quadrature {
  Board& board;
  int b = 3;
  std::int64_t count = 0;  // of changes, four a pulse
  int to_do = 0, direction = 1;
  std::uint64_t cycles = 0;
  void change() {
    count += direction;
    const int phase = static_cast<int>(((count % 4) + 4) % 4);  // 00, 10, 11, 01: A leads going up
    board.drive(2, phase == 1 || phase == 2);
    board.drive(b, phase == 2 || phase == 3);
  }
  void next() {
    if (to_do <= 0) return;
    --to_do;
    change();
    board.after(cycles, [this] { next(); });
  }
  void turn(int changes, std::uint64_t each) {
    direction = changes < 0 ? -1 : 1;
    to_do = std::abs(changes);
    cycles = each;
    next();
  }
};

void outside() {
  Session s("check_outside");
  Quadrature encoder{s.board};
  s.board.drive(7, true);
  // an HC-SR04: 450 µs after the trigger falls, the echo is high for as long as the sound takes
  double metres = 0.02;
  std::vector<std::uint64_t> triggers;
  std::uint64_t rose = 0;
  std::vector<double> widths;
  s.board.on_change(12, [&](bool high) {
    if (high) {
      rose = s.board.cycle();
      triggers.push_back(rose);
      return;
    }
    widths.push_back((s.board.cycle() - rose) / 16.0);
    s.board.after(450 * 16, [&] {
      s.board.drive(4, true);
      s.board.after(static_cast<std::uint64_t>(metres / 0.0001715 * 16.0), [&] { s.board.drive(4, false); });
    });
  });
  s.poll(20);
  s.board.drive(2, false);  // after the program took the pins: its pull-ups would undo it
  s.board.drive(3, false);
  s.link.go(1);
  s.board.volts(0, 2.5);
  s.board.volts(5, 1.0);
  s.poll(100);
  CHECK(!s.signals.empty());
  if (s.signals.empty()) return;
  CHECK_NEAR(s.signals.back().values[4], 0.5, 0.0021);
  CHECK_NEAR(s.signals.back().values[5], 0.2, 0.0021);
  CHECK(s.signals.back().values[3] == 1);
  s.board.drive(7, false);
  for (const double distance : {0.02, 1.0, 4.0}) {
    metres = distance;
    s.poll(200);
    CHECK_NEAR(s.signals.back().values[2], distance, 0.003);
  }
  CHECK(s.signals.back().values[3] == 0);
  CHECK(!widths.empty());
  if (!widths.empty()) CHECK(widths.back() >= 10.0 && widths.back() <= 20.0);  // an HC-SR04 wants 10 µs or more
  for (std::size_t i = 1; i < triggers.size(); ++i) CHECK((triggers[i] - triggers[i - 1]) / 16000.0 >= 59.0);

  // two turns forward at 10 turns a second (360 pulses a turn), then one back
  const double pi = std::numbers::pi;
  const double start = s.signals.back().values[0];  // taking the pins from their pull-ups moved it a count
  CHECK_NEAR(start, 0.0, 0.01);
  encoder.turn(2 * 1440, 16'000'000 / 14400);
  s.poll(100);
  CHECK_NEAR(s.signals.back().values[1], 20 * pi, 0.02 * 20 * pi);
  s.poll(150);
  CHECK_NEAR(s.signals.back().values[0] - start, 4 * pi, 1e-4);
  CHECK(s.signals.back().values[1] == 0);
  encoder.turn(-1440, 16'000'000 / 14400);
  s.poll(150);
  CHECK_NEAR(s.signals.back().values[0] - start, 2 * pi, 1e-4);

  // how fast can it turn before counts are lost: changes of A and B `each` cycles apart, a turn at a time
  int fastest = 0;
  for (int each = 640; each >= 40; each -= 8) {
    const float before = s.signals.back().values[0];
    encoder.turn(1440, each);
    s.poll(1440.0 * each / 16000.0 + 30);
    if (std::fabs(s.signals.back().values[0] - before - 2 * pi) > 1e-3) break;
    fastest = each;
  }
  CHECK(fastest != 0 && fastest <= 400);
  std::printf("encoder: every count kept down to a change each %d cycles (%.0f turns a second at 360 pulses)\n", fastest,
              16e6 / fastest / 1440.0);
}

// A modelled motor and its encoder, and the knob as it is set: what closes a motor speed flow.
struct Motor {
  double full, tau;  // rad/s at full duty, and its time constant in seconds
  int counts;        // changes of the encoder's two signals in a turn
  double knob;       // volts at A0
  double asked;      // rad/s, which the knob then asks for
  int b = 3;         // the pin of the encoder's B
};

// the motor speed flow, closed around `motor`
// `program` gives the speed asked for as its first signal and the measured one as its second
void motor_closed(const std::string& program, const Motor& motor) {
  Session s(program);
  Quadrature encoder{s.board, motor.b};
  s.board.volts(0, motor.knob);  // where there is one
  double speed = 0, angle = 0, high_at_last = 0;
  double outside = 0;  // ms: the last time the shaft was more than 2 % from what was asked
  auto& pwm = s.board.watch(9);
  std::uint64_t seen = s.board.cycle();
  bool level = false;
  std::function<void()> model = [&] {
    // the duty of the last millisecond, from the pin's own changes
    const std::uint64_t now = s.board.cycle();
    std::uint64_t high = 0, from = seen;
    for (const auto& e : pwm) {
      if (level) high += e.cycle - from;
      level = e.high, from = e.cycle;
    }
    if (level) high += now - from;
    pwm.clear();
    const double duty = static_cast<double>(high) / static_cast<double>(now - seen), dt = (now - seen) / 16e6;
    seen = now;
    high_at_last = duty;
    speed += dt / motor.tau * (motor.full * duty - speed);
    angle += speed * dt;
    if (std::fabs(speed - motor.asked) > 0.02 * motor.asked) outside = s.board.ms();
    const std::int64_t target = static_cast<std::int64_t>(angle / (2 * std::numbers::pi) * motor.counts);
    const int changes = static_cast<int>(target - encoder.count);
    for (int i = 0; i < std::abs(changes); ++i)
      s.board.after(16000ull * (i + 1) / (std::abs(changes) + 1), [&encoder, changes] {
        encoder.direction = changes < 0 ? -1 : 1;
        encoder.change();
      });
    s.board.after(16000, model);
  };
  s.poll(20);
  s.board.drive(2, false);
  s.board.drive(3, false);
  seen = s.board.cycle();
  pwm.clear();
  level = s.board.level(9);
  s.board.after(16000, model);
  const double began = s.board.ms();
  s.link.go(5);
  s.poll(6000);
  const double settled = (outside - began) / 1000;
  CHECK(!s.signals.empty());
  if (s.signals.empty()) return;
  CHECK_NEAR(s.signals.back().values[0], motor.asked, 0.3);
  CHECK_NEAR(speed, motor.asked, 0.05 * motor.asked);
  double mean = 0;
  for (std::size_t i = s.signals.size() - 20; i < s.signals.size(); ++i) mean += s.signals[i].values[1] / 20;
  CHECK_NEAR(mean, motor.asked, 0.05 * motor.asked);
  CHECK(s.signals.back().late == 0);
  std::printf("motor flow: asked %.1f, measured %.1f rad/s, duty %.2f, the shaft within 2 %% after %.2f s\n",
              s.signals.back().values[0], mean, high_at_last, settled);
  if (program != "motor_speed") return;
  CHECK(settled < 0.6);
  s.link.set(1, 0.05f);  // kp, while it runs
  s.poll(100);
  CHECK(s.link.settled());
}

// the example's own motor, Pololu's #4884, with its knob at 10 rad/s; and the motor of Simplicial's written program
void motor_flow() { motor_closed("motor_speed", {17.92, 0.057, 408 * 4, 3.125, 10.0}); }
void written_motor() { motor_closed("written_motor", {100.0, 0.36, 360 * 4, 2.5, 50.0, 16}); }

// A program Simplicial wrote from the pin blocks (their code_test.cpp): what only a board shows, that the pins are set up
// and each block's call does on them what it says. Its signals: the distance, the shaft's speed and angle, what goes to
// the dimmed light, to the lamp and to the servo. The distance sensor, the servo and the encoder's B are on A2 to A5,
// pins 16 to 19, as digital pins.
void written_pins() {
  Session s("written_pins");
  double metres = 0.5;
  s.board.on_change(17, [&](bool high) {
    if (high) return;
    s.board.after(450 * 16, [&] {
      s.board.drive(18, true);
      s.board.after(static_cast<std::uint64_t>(metres / 0.0001715 * 16.0), [&] { s.board.drive(18, false); });
    });
  });
  s.poll(20);
  for (const int pin : {6, 8, 17, 19}) CHECK(s.board.is_output(pin));
  for (const int pin : {2, 7, 16, 18}) CHECK(!s.board.is_output(pin));
  CHECK(s.board.level(7));  // the pull-up
  s.board.drive(2, false);
  s.board.drive(16, false);
  s.board.volts(0, 2.5);
  s.board.volts(1, 2.5);
  s.link.go(1);
  s.poll(200);
  CHECK(!s.signals.empty());
  if (s.signals.empty()) return;
  CHECK_NEAR(s.signals.back().values[3], 0.5, 0.0021);
  CHECK(s.signals.back().values[4] == 0 && !s.board.level(8));
  CHECK_NEAR(s.signals.back().values[0], 0.5, 0.003);
  CHECK_NEAR(s.signals.back().values[5], 90.0, 0.2);
  const Wave light = wave(s.board, 6, 40);
  CHECK_NEAR(light.duty, 0.5, 0.005);
  s.poll(20);
  const Wave servo = wave(s.board, 19, 100);
  CHECK_NEAR(servo.width, 1472.0, 6.0);
  CHECK_NEAR(servo.period, 20000.0, 2.0);
  s.poll(20);
  s.board.drive(7, false);  // the button pressed
  s.poll(50);
  CHECK(s.signals.back().values[4] == 1 && s.board.level(8));
  const double pi = std::numbers::pi;
  const double start = s.signals.back().values[2];
  Quadrature encoder{s.board, 16};
  encoder.turn(1440, 16'000'000 / 14400);  // a turn in a tenth of a second
  s.poll(60);
  CHECK_NEAR(s.signals.back().values[1], 20 * pi, 0.03 * 20 * pi);
  s.poll(100);
  CHECK_NEAR(s.signals.back().values[2] - start, 2 * pi, 1e-4);
  CHECK(s.signals.back().values[1] == 0);
  CHECK(s.signals.back().late == 0 && s.stopped.empty());
}

void flow_step() {
  Session s("check_flow");
  s.board.volts(0, 2.5);
  s.poll(30);
  s.link.go(1);
  s.poll(1000);
  CHECK(s.signals.size() > 90);
  double sum = 0, worst = 0;
  for (const auto& f : s.signals) sum += f.values[0], worst = std::max<double>(worst, f.values[0]);
  if (!s.signals.empty())
    std::printf("the flow's step: %.0f us on average, %.0f at most; %.0f bytes of RAM never used\n",
                sum / s.signals.size(), worst, static_cast<double>(s.signals.back().values[1]));
}

void line_carries() {
  Session s("check_line");  // 28 signals every 3 ms: 41 kB/s of the line's 50
  s.poll(30);
  s.link.go(1);
  s.poll(1000);
  CHECK(s.signals.size() > 320);
  std::uint32_t missing = 0;
  for (std::size_t i = 1; i < s.signals.size(); ++i) missing += s.signals[i].step - s.signals[i - 1].step - 1;
  CHECK(missing == 0);
  CHECK(!s.signals.empty() && s.signals.back().values.size() == 28 &&
        s.signals.back().values[27] == s.signals.back().values[0] + 27);
}

// The computer's side of a run with a model behind the pins, frame by frame: Simplicial's own is tried in Simplicial.
struct Frames {
  struct Outs {
    std::uint32_t step = 0;
    std::uint16_t late = 0, waited = 0;
    std::vector<float> written, signals;
    double ms = 0;  // when it came
  };
  Board& board;
  sbp::Reader<512> reader{};
  std::vector<std::vector<std::uint8_t>> heard{};  // frames: type and payload
  std::vector<double> heard_ms{};
  std::size_t taken = 0;  // of the frames, by outs()

  void send(std::vector<std::uint8_t> body) {
    std::vector<std::uint8_t> out(sbp::frame_size(static_cast<std::uint16_t>(body.size())));
    board.write(out.data(), sbp::frame(body.data(), static_cast<std::uint16_t>(body.size()), out.data()));
  }
  void pins(std::uint32_t step, std::uint8_t flags, const std::vector<float>& values) {
    std::vector<std::uint8_t> body(6 + 4 * values.size());
    body[0] = sbp::PINS;
    std::memcpy(&body[1], &step, 4);
    body[5] = flags;
    std::memcpy(&body[6], values.data(), 4 * values.size());
    send(body);
  }
  void poll(double ms) {
    std::uint8_t buf[256];
    for (const double until = board.ms() + ms; board.ms() < until && !board.crashed();) {
      const int n = board.read(buf, sizeof buf, milliseconds(1));
      for (int i = 0; i < n; ++i)
        if (const std::uint16_t size = reader.feed(buf[i]))
          heard.emplace_back(reader.body, reader.body + size), heard_ms.push_back(board.ms());
    }
  }
  // the next OUTS of a step, waited for up to 100 ms: 3 values written and 6 signals
  bool outs(std::uint32_t step, Outs& to) {
    for (const double until = board.ms() + 100; board.ms() < until && !board.crashed(); poll(1)) {
      while (taken < heard.size()) {
        const auto& body = heard[taken];
        const double at = heard_ms[taken++];
        if (body[0] != sbp::OUTS || body.size() != 11 + 4 * 9) continue;
        std::memcpy(&to.step, &body[1], 4);
        std::memcpy(&to.late, &body[5], 2);
        std::memcpy(&to.waited, &body[9], 2);
        to.written.resize(3), to.signals.resize(6), to.ms = at;
        std::memcpy(to.written.data(), &body[11], 12);
        std::memcpy(to.signals.data(), &body[23], 24);
        if (to.step == step) return true;
      }
    }
    return false;
  }
  std::vector<std::uint8_t> last(std::uint8_t type) const {
    for (auto it = heard.rbegin(); it != heard.rend(); ++it)
      if ((*it)[0] == type) return *it;
    return {};
  }
};

void model_behind() {
  Board board;
  board.load(elf("check_model"));
  // A0 half way, the button pressed, the shaft at 1.5 rad turning at -2.5 rad/s, 0.75 m to the wall
  const std::vector<float> values = {0.5f, 1.0f, 1.5f, -2.5f, 0.75f};
  Frames::Outs o;
  {
    Frames line{board};
    line.poll(300);
    const auto hello = line.last(sbp::HELLO);
    CHECK(hello.size() == 18 && (hello[14] & sbp::FLAG_PINS) && !(hello[14] & sbp::FLAG_STEPPING));
    // no pin is set up, so what is wired to the board stays still: no output, and no pull-up
    for (const int pin : {6, 8, 9, 10}) CHECK(!board.is_output(pin));
    CHECK(!board.level(7));
    double from = board.ms();
    line.pins(0, 0, values);  // before GO each is answered at once
    CHECK(line.outs(0, o));
    const double probe = o.ms - from;
    CHECK(probe < 8.0);
    line.send({sbp::GO, 0});
    line.poll(60);
    CHECK(line.taken == line.heard.size());  // step 0 waits for its own values, not the ones that timed the line
    line.pins(0, 0, values);
    CHECK(line.outs(0, o));
    CHECK(o.written == std::vector<float>({0.5f, 1.0f, 45.0f}));
    CHECK(o.signals[0] == 0.5f && o.signals[1] == 1.0f && o.signals[2] == 1.5f && o.signals[3] == -2.5f &&
          o.signals[4] == 0.75f);
    CHECK(o.signals[5] >= 150.0f);  // a reading takes as long as a real one
    CHECK(o.late == 0 && o.waited == 0);
    double before = o.ms;
    for (std::uint32_t k = 1; k <= 10; ++k) {
      line.pins(k, 0, values);
      CHECK(line.outs(k, o));
      if (k > 1) CHECK_NEAR(o.ms - before, 20.0, 1.0);  // on the board's clock
      CHECK(o.late == 0 && o.waited == 0);
      before = o.ms;
    }
    from = board.ms();
    line.pins(10, 0, values);  // its answer was lost
    CHECK(line.outs(10, o));
    CHECK(o.ms - from < 8.0);
    line.poll(100);  // a computer that is late: the step waits for it, and is no late step of the board's
    CHECK(line.taken == line.heard.size());
    from = board.ms();
    line.pins(11, 0, values);
    CHECK(line.outs(11, o));
    CHECK(o.ms - from < 8.0 && o.late == 0 && o.waited == 1);
    before = o.ms;
    line.pins(12, 0, values);
    CHECK(line.outs(12, o));
    CHECK_NEAR(o.ms - before, 20.0, 1.0);
    line.poll(700);  // one that is silent longer: no pin is set up, so there is nothing to switch off
    CHECK(line.last(sbp::STOPPED).empty());
    std::printf("a step and back before GO: %.1f ms\n", probe);
  }
  // a step the board has no clock for runs as its values come
  board.reset();
  Frames line{board};
  line.poll(150);
  line.pins(0, sbp::PINS_CLOCKLESS, values);
  CHECK(line.outs(0, o));
  line.send({sbp::GO, 0});
  line.poll(5);
  line.taken = line.heard.size();
  for (std::uint32_t k = 0; k <= 5; ++k) {
    const double from = board.ms();
    line.pins(k, sbp::PINS_CLOCKLESS, values);
    CHECK(line.outs(k, o));
    CHECK(o.ms - from < 8.0 && o.late == 0);
    if (k == 2) line.poll(700);
  }
  CHECK(line.last(sbp::STOPPED).empty());
  line.send({sbp::STOP});
  line.poll(20);
  const auto stopped = line.last(sbp::STOPPED);
  CHECK(stopped.size() == 6 && stopped[1] == sbp::BY_COMPUTER);
}

// The whole way a program gets onto a board: avrdude, over a pseudo terminal, to the bootloader, which starts it.
void upload(const std::string& avrdude, const std::string& optiboot) {
  Board board;
  board.load_hex(optiboot);
  board.boot_at(0x7E00);
  const int master = ::posix_openpt(O_RDWR | O_NOCTTY | O_NONBLOCK);
  CHECK(master >= 0 && ::grantpt(master) == 0 && ::unlockpt(master) == 0);
  const std::string port = ::ptsname(master);
  const std::string hex = "flash:w:" + programs + "/blink_alone/program.hex:i";
  const std::string bin = avrdude + "/bin/avrdude", conf = avrdude + "/etc/avrdude.conf";
  const pid_t child = ::fork();
  if (child == 0) {
    ::execl(bin.c_str(), "avrdude", "-C", conf.c_str(), "-c", "arduino", "-p", "atmega328p", "-P", port.c_str(), "-b",
            "115200", "-D", "-U", hex.c_str(), static_cast<char*>(nullptr));
    ::_exit(127);
  }
  bool started = false;
  int status = 0;
  const auto begun = std::chrono::steady_clock::now();
  while (::waitpid(child, &status, WNOHANG) == 0) {
    pollfd p{master, POLLIN, 0};
    std::uint8_t buf[512];
    if (::poll(&p, 1, 1) > 0) {
      if (const auto n = ::read(master, buf, sizeof buf); n > 0) {
        if (!started) {
          // As on a board: opening the port resets it, and the bootloader blinks for 0.4 s before it listens. A
          // pseudo terminal has no reset line to wait for, so avrdude's first bytes are held back that long.
          board.reset(), board.boot_at(0x7E00), started = true;
          board.run_ms(500);
        }
        board.write(buf, static_cast<int>(n));
      }
    }
    if (started) {
      const int n = board.read(buf, sizeof buf, milliseconds(1));
      if (n > 0) CHECK(::write(master, buf, static_cast<std::size_t>(n)) == n);
    }
    if (std::chrono::steady_clock::now() - begun > std::chrono::seconds(60)) {
      ::kill(child, SIGKILL);
      ::waitpid(child, &status, 0);
      break;
    }
  }
  ::close(master);
  CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
  auto& light = board.watch(13);
  board.run_ms(3000);  // the bootloader's second, then the program
  CHECK(light.size() >= 3);
}

void run(std::initializer_list<std::pair<const char*, void (*)()>> tests) {
  for (const auto& [name, test] : tests) {
    const int before = failures;
    std::printf("-- %s\n", name);
    const auto from = std::chrono::steady_clock::now();
    test();
    std::printf("   %s (%.1f s)\n", failures == before ? "ok" : "FAILED",
                std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count());
  }
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) return 2;
  std::setvbuf(stdout, nullptr, _IOLBF, 0);
  programs = argv[1];
  if (argc == 5 && std::string(argv[2]) == "--upload") {
    upload(argv[3], argv[4]);
  } else if (argc == 3 && std::string(argv[2]) == "--written") {
    run({{"written pins", written_pins}, {"written motor", written_motor}});
  } else {
    run({
        {"run mode", run_mode},     {"stopAll", stops_itself},  {"late stops", late_stops},
        {"silent computer", silent_computer},
        {"restarts", restarts},     {"noise", noise},           {"alone", alone},
        {"input blocks", input_blocks}, {"PWM", pwm_block},     {"servo", servo_block},
        {"from outside", outside},  {"motor flow", motor_flow}, {"step time", flow_step},
        {"line", line_carries}, {"model behind the pins", model_behind}});
  }
  std::printf("%d failed\n", failures);
  return failures != 0;
}
