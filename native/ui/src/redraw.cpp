#include "shiba/ui/redraw.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>

namespace shiba::ui {
namespace {

using Clock = std::chrono::steady_clock;
constexpr int64_t kNone = std::numeric_limits<int64_t>::max();
std::atomic<int64_t> g_deadline{kNone};  // steady_clock ms

int64_t nowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
}

}  // namespace

void requestRedrawIn(int ms, std::source_location where) {
  static const bool debug = [] {
    const char* v = std::getenv("SHIBA_REDRAW_DEBUG");
    return v != nullptr && v[0] == '1';
  }();
  if (debug) std::fprintf(stderr, "redraw in %d ms from %s:%u\n", ms, where.file_name(), static_cast<unsigned>(where.line()));
  const int64_t want = nowMs() + std::max(0, ms);
  int64_t cur = g_deadline.load();
  while (want < cur && !g_deadline.compare_exchange_weak(cur, want)) {
  }
}

namespace {
std::atomic<int64_t> g_lastInput{nowMs()};
}

void noteUserInput() { g_lastInput = nowMs(); }
int64_t msSinceUserInput() { return nowMs() - g_lastInput; }

int takeRedrawTimeout() {
  const int64_t d = g_deadline.load();
  if (d == kNone) return -1;
  const int64_t left = d - nowMs();
  if (left <= 0) {
    // Consume only the request we looked at; a newer, earlier one stays.
    int64_t expected = d;
    g_deadline.compare_exchange_strong(expected, kNone);
    return 0;
  }
  return static_cast<int>(std::min<int64_t>(left, std::numeric_limits<int>::max()));
}

}  // namespace shiba::ui
