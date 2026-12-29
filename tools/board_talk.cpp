// Talks to a board over the library's protocol, for trying things out:
//   board-talk list
//   board-talk peek PORT      what the board says, sending nothing but one ask: a running program goes on
//   board-talk run PORT [--every N] [--seconds S] [--set INDEX=VALUE@T]... [--stop-at T] [--silent-at T] [--print N]
// Prints the hellos, every Nth signal frame (--print), what stopped it, and the line's rate.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "paperboat/boards/board_link.hpp"

using namespace paperboat::core;
using std::chrono::milliseconds;
using Clock = std::chrono::steady_clock;

namespace {

struct Counting final : BoardPort {
  BoardPort& port;
  std::size_t in = 0, out = 0;
  explicit Counting(BoardPort& p) : port(p) {}
  int read(std::uint8_t* to, int n, milliseconds wait) override {
    const int got = port.read(to, n, wait);
    if (got > 0) in += static_cast<std::size_t>(got);
    return got;
  }
  bool write(const std::uint8_t* data, int n) override {
    out += static_cast<std::size_t>(n);
    return port.write(data, n);
  }
};

struct Set {
  int index;
  float value;
  double at;
  bool done = false;
};

double since(Clock::time_point t) { return std::chrono::duration<double>(Clock::now() - t).count(); }

int run(int argc, char** argv) {
  const std::string path = argv[0];
  int every = 1, print = 1;
  double seconds = 2, stop_at = -1, silent_at = -1;
  std::vector<Set> sets;
  for (int i = 1; i + 1 < argc; i += 2) {
    const std::string k = argv[i], v = argv[i + 1];
    if (k == "--every") every = std::atoi(v.c_str());
    else if (k == "--seconds") seconds = std::atof(v.c_str());
    else if (k == "--stop-at") stop_at = std::atof(v.c_str());
    else if (k == "--silent-at") silent_at = std::atof(v.c_str());
    else if (k == "--print") print = std::atoi(v.c_str());
    else if (k == "--set") {
      Set s{};
      if (std::sscanf(v.c_str(), "%d=%f@%lf", &s.index, &s.value, &s.at) != 3) return 2;
      sets.push_back(s);
    } else
      return 2;
  }
  const auto opened_at = Clock::now();
  OpenedPort opened = open_serial(path);
  if (!opened.port) {
    std::fprintf(stderr, "cannot open %s: %s\n", path.c_str(), opened.why.c_str());
    return 1;
  }
  Counting port(*opened.port);
  BoardLink link(port);
  bool hello = false;
  BoardHello last{};
  Clock::time_point started{};
  std::uint32_t frames = 0, gaps = 0, next_step = 0;
  std::size_t signal_bytes = 0;
  double first_frame = -1, last_frame = -1;
  struct Range {
    double min = 1e300, max = -1e300, sum = 0;
  };
  std::vector<Range> ranges;
  link.on_hello = [&](const BoardHello& h) {
    if (!hello || h.why != last.why || h.stepping != last.stepping)
      std::printf("hello +%.3fs version %d program %08x ran %u ms, before %u ms, %s%s why %d, %d values, %d signals\n",
                  since(opened_at), h.version, h.program, h.ran_ms, h.ran_before_ms, h.alone ? "alone " : "",
                  h.stepping ? "stepping" : "waiting", h.why, h.values, h.signals);
    hello = true;
    last = h;
  };
  link.on_signals = [&](const BoardSignals& s) {
    const double t = since(started);
    if (first_frame < 0) first_frame = t, next_step = s.step;
    gaps += (s.step - next_step) / static_cast<std::uint32_t>(every);
    next_step = s.step + static_cast<std::uint32_t>(every);
    last_frame = t;
    signal_bytes += 13 + 4 * s.values.size();
    ranges.resize(std::max(ranges.size(), s.values.size()));
    for (std::size_t i = 0; i < s.values.size(); ++i) {
      const double v = s.values[i];
      ranges[i] = {std::min(ranges[i].min, v), std::max(ranges[i].max, v), ranges[i].sum + v};
    }
    if (print && frames % static_cast<std::uint32_t>(print) == 0) {
      std::printf("%.4f step %u late %u took %u us:", t, s.step, s.late, s.step_us);
      for (float v : s.values) std::printf(" %.6g", static_cast<double>(v));
      std::printf("\n");
    }
    ++frames;
  };
  bool stopped = false;
  link.on_stopped = [&](const BoardStopped& s) {
    if (!stopped) std::printf("stopped +%.3fs why %d at step %u\n", since(started), s.why, s.step);
    stopped = true;
  };
  // the board speaks first; if its hello was lost, ask once the bootloader is surely gone
  while (!hello && since(opened_at) < 5) {
    if (!link.poll(milliseconds(50))) return std::fprintf(stderr, "port gone\n"), 1;
    static double asked = 0;
    if (!hello && since(opened_at) > 2.5 && since(opened_at) - asked > 0.3) link.ask(), asked = since(opened_at);
  }
  if (!hello) return std::fprintf(stderr, "no hello\n"), 1;
  started = Clock::now();
  link.go(static_cast<std::uint8_t>(every));
  bool stop_sent = false;
  while (since(started) < seconds && (silent_at < 0 || since(started) < silent_at)) {
    for (Set& s : sets)
      if (!s.done && since(started) >= s.at) link.set(static_cast<std::uint8_t>(s.index), s.value), s.done = true;
    if (stop_at >= 0 && !stop_sent && since(started) >= stop_at) link.stop(), stop_sent = true;
    if (!link.poll(milliseconds(10))) return std::fprintf(stderr, "port gone\n"), 1;
  }
  if (silent_at >= 0) {  // says nothing more, and listens to what the board does
    std::printf("silent from +%.3fs\n", since(started));
    sbp::Reader<256> reader;
    std::uint32_t last_step = 0;
    while (since(started) < seconds) {
      std::uint8_t in[512];
      const int n = port.read(in, sizeof in, milliseconds(20));
      for (int i = 0; i < n; ++i)
        if (const auto length = reader.feed(in[i])) {
          if (reader.body[0] == sbp::SIGNALS && length >= 7)
            last_step = reader.body[1] | reader.body[2] << 8 | reader.body[3] << 16 | static_cast<std::uint32_t>(reader.body[4]) << 24;
          if (reader.body[0] == sbp::STOPPED) std::printf("stopped +%.3fs why %d, last step heard %u\n", since(started), reader.body[1], last_step);
        }
    }
  }
  if (!stopped && silent_at < 0) {
    link.stop();
    for (const auto t = Clock::now(); !stopped && since(t) < 0.5;) link.poll(milliseconds(10));
  }
  const double span = last_frame - first_frame;
  std::printf("frames %u, missing %u, settled %d, signal bytes %zu in %.3f s = %.0f B/s\n", frames, gaps, link.settled(),
              signal_bytes, span, span > 0 ? static_cast<double>(signal_bytes) / span : 0.0);
  for (std::size_t i = 0; frames && i < ranges.size(); ++i)
    std::printf("signal %zu: min %.6g mean %.6g max %.6g\n", i, ranges[i].min, ranges[i].sum / frames, ranges[i].max);
  return 0;
}

int peek(const std::string& path) {
  const auto opened_at = Clock::now();
  OpenedPort opened = open_serial(path);
  if (!opened.port) return std::fprintf(stderr, "cannot open %s: %s\n", path.c_str(), opened.why.c_str()), 1;
  BoardLink link(*opened.port);
  bool hello = false, asked = false;
  link.on_hello = [&](const BoardHello& h) {
    if (!hello)
      std::printf("hello +%.3fs %s program %08x ran %u ms, before %u ms, %s\n", since(opened_at),
                  asked ? "(asked)" : "(by itself)", h.program, h.ran_ms, h.ran_before_ms, h.stepping ? "stepping" : "waiting");
    hello = true;
  };
  while (!hello && since(opened_at) < 4) {
    if (!asked && since(opened_at) > 2.5) link.ask(), asked = true;
    if (!link.poll(milliseconds(20))) return std::fprintf(stderr, "port gone\n"), 1;
  }
  return hello ? 0 : (std::printf("no hello\n"), 1);
}

}  // namespace

int main(int argc, char** argv) {
  std::setvbuf(stdout, nullptr, _IOLBF, 0);
  if (argc >= 2 && std::strcmp(argv[1], "list") == 0) {
    for (const FoundBoard& f : find_boards())
      std::printf("%s %s %s\n", f.path.c_str(), f.usb.c_str(), f.chip.c_str());
    return 0;
  }
  if (argc >= 3 && std::strcmp(argv[1], "run") == 0) return run(argc - 2, argv + 2);
  if (argc == 3 && std::strcmp(argv[1], "peek") == 0) return peek(argv[2]);
  std::fprintf(stderr, "usage: board-talk list | run PORT [--every N] [--seconds S] [--set I=V@T] [--stop-at T] [--silent-at T] [--print N]\n");
  return 2;
}
