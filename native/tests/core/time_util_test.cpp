#include <doctest/doctest.h>

#include <regex>
#include <set>

#include "shiba/core/ids.hpp"
#include "shiba/core/time_util.hpp"

using namespace shiba::core;

TEST_CASE("fromLocal normalises overflow like the JS Date constructor") {
  CHECK(fromLocal(2026, 12, 1) == fromLocal(2027, 0, 1));
  CHECK(fromLocal(2026, 2, 0) == fromLocal(2026, 1, 28));
  CHECK(fromLocal(2024, 2, 0) == fromLocal(2024, 1, 29));
  const LocalTime lt = toLocal(fromLocal(2026, 6, 9, 13, 45, 12, 345));
  CHECK(lt.year == 2026);
  CHECK(lt.month == 6);
  CHECK(lt.day == 9);
  CHECK(lt.hour == 13);
  CHECK(lt.minute == 45);
  CHECK(lt.second == 12);
  CHECK(lt.ms == 345);
  CHECK(lt.weekday == 4);  // 2026-07-09 is a Thursday
}

TEST_CASE("day helpers") {
  const TimeMs t = fromLocal(2026, 6, 9, 13, 45);
  CHECK(startOfLocalDay(t) == fromLocal(2026, 6, 9));
  CHECK(addLocalDays(t, 23) == fromLocal(2026, 7, 1, 13, 45));
  CHECK(startOfLocalMonth(t) == fromLocal(2026, 6, 1));
  CHECK(daysInLocalMonth(2026, 1) == 28);
  CHECK(daysInLocalMonth(2028, 1) == 29);
  CHECK(localDateKey(t) == "2026-07-09");
}

TEST_CASE("UTC keys and ISO strings") {
  const TimeMs t = 1783584240000;  // 2026-07-09T08:04:00.000Z
  CHECK(toIsoString(t) == "2026-07-09T08:04:00.000Z");
  CHECK(utcDateKey(t) == "2026-07-09");
  CHECK(parseIsoString("2026-07-09T08:04:00.000Z") == t);
  CHECK(parseIsoString("2026-07-09T17:04:00+09:00") == t);
  CHECK(parseIsoString("2026-07-09") == 1783555200000);
  CHECK(parseIsoString("garbage") == 0);
  CHECK(isoWeekKey(t) == "2026-W28");
  CHECK(isoWeekKey(parseIsoString("2027-01-01T00:00:00Z")) == "2026-W53");
  CHECK(isoWeekKey(parseIsoString("2025-12-29T00:00:00Z")) == "2026-W01");
}

TEST_CASE("newId is a v4 UUID") {
  const std::regex re("^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$");
  std::set<std::string> seen;
  for (int i = 0; i < 1000; ++i) {
    const std::string id = newId();
    CHECK(std::regex_match(id, re));
    seen.insert(id);
  }
  CHECK(seen.size() == 1000);
}
