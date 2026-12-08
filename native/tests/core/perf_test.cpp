// Phase 1 exit criterion: appending a session with 100,000 stored takes under
// 2 ms (median of 100 appends). Asserted in Release builds, printed in Debug.
#include <doctest/doctest.h>

#include <algorithm>
#include <chrono>
#include <cstdio>

#include "core_data_support.hpp"
#include "shiba/core/stores/app_usage.hpp"

using namespace shiba;
using namespace shiba::core;

TEST_CASE("perf: appendAppUsageSession with 100k sessions stored") {
  test::ScratchDir dir("perf");
  auto db = test::openTestDb(dir.path, false);
  REQUIRE(db);
  const char* apps[] = {"Google Chrome", "Visual Studio Code", "Slack", "Steam", "Finder", "iTerm2", "Notion"};
  const TimeMs t0 = 1700000000000;
  std::vector<AppUsageSession> seed;
  seed.reserve(100000);
  for (int i = 0; i < 100000; ++i) {
    const TimeMs start = t0 + static_cast<TimeMs>(i) * 60000;
    seed.push_back({newId(), apps[i % 7], std::string("/Applications/") + apps[i % 7] + ".app", start, start + 59000, 59000});
  }
  REQUIRE(restoreAppUsageSessions(*db, seed));

  std::vector<double> ms;
  for (int i = 0; i < 100; ++i) {
    const TimeMs start = t0 + (100000LL + i) * 60000;
    AppUsageSession s{newId(), apps[i % 7], std::nullopt, start, start + 60000, 60000};
    const auto a = std::chrono::steady_clock::now();
    REQUIRE(appendAppUsageSession(*db, s));
    ms.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count());
  }
  std::sort(ms.begin(), ms.end());
  const double median = (ms[49] + ms[50]) / 2;
  std::printf("[perf] appendAppUsageSession, 100k stored: median %.3f ms, p90 %.3f ms, max %.3f ms\n", median, ms[89],
              ms.back());
  CHECK(listAppUsageSessions(*db).size() == 100100);
#ifdef NDEBUG
  CHECK(median < 2.0);
#endif
}
