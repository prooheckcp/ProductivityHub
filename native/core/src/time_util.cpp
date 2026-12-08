#include "shiba/core/time_util.hpp"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <ctime>

namespace shiba::core {

namespace {

std::atomic<TimeMs> gFixedNow{0};

bool localtimeSafe(std::time_t secs, std::tm& out) {
#if defined(_WIN32)
  return localtime_s(&out, &secs) == 0;
#else
  return localtime_r(&secs, &out) != nullptr;
#endif
}

bool gmtimeSafe(std::time_t secs, std::tm& out) {
#if defined(_WIN32)
  return gmtime_s(&out, &secs) == 0;
#else
  return gmtime_r(&secs, &out) != nullptr;
#endif
}

// Floor division so negative timestamps (pre-1970) split correctly.
int64_t floorDiv(int64_t a, int64_t b) {
  int64_t q = a / b;
  if ((a % b != 0) && ((a < 0) != (b < 0))) --q;
  return q;
}

// Days since 1970-01-01 for a proleptic Gregorian civil date (Howard Hinnant).
int64_t daysFromCivil(int64_t y, unsigned m, unsigned d) {
  y -= m <= 2;
  const int64_t era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = static_cast<unsigned>(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + static_cast<int64_t>(doe) - 719468;
}

}  // namespace

TimeMs nowMs() {
  const TimeMs fixed = gFixedNow.load();
  if (fixed != 0) return fixed;
  using namespace std::chrono;
  return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}

void setNowForTesting(TimeMs fixedNow) { gFixedNow.store(fixedNow); }

LocalTime toLocal(TimeMs t) {
  const int64_t secs = floorDiv(t, 1000);
  const int ms = static_cast<int>(t - secs * 1000);
  std::tm tm{};
  localtimeSafe(static_cast<std::time_t>(secs), tm);
  LocalTime lt;
  lt.year = tm.tm_year + 1900;
  lt.month = tm.tm_mon;
  lt.day = tm.tm_mday;
  lt.hour = tm.tm_hour;
  lt.minute = tm.tm_min;
  lt.second = tm.tm_sec;
  lt.ms = ms;
  lt.weekday = tm.tm_wday;
  return lt;
}

TimeMs fromLocal(int year, int month, int day, int hour, int minute, int second, int ms) {
  // Normalise milliseconds into seconds first so mktime only sees whole seconds.
  int64_t extraSecs = floorDiv(ms, 1000);
  int msRem = static_cast<int>(ms - extraSecs * 1000);
  std::tm tm{};
  tm.tm_year = year - 1900;
  tm.tm_mon = month;
  tm.tm_mday = day;
  tm.tm_hour = hour;
  tm.tm_min = minute;
  tm.tm_sec = second + static_cast<int>(extraSecs);
  tm.tm_isdst = -1;  // let the C library decide, like Date does
  const std::time_t secs = std::mktime(&tm);
  return static_cast<TimeMs>(secs) * 1000 + msRem;
}

TimeMs startOfLocalDay(TimeMs t) {
  const LocalTime lt = toLocal(t);
  return fromLocal(lt.year, lt.month, lt.day);
}

TimeMs addLocalDays(TimeMs t, int days) {
  const LocalTime lt = toLocal(t);
  return fromLocal(lt.year, lt.month, lt.day + days, lt.hour, lt.minute, lt.second, lt.ms);
}

TimeMs startOfLocalMonth(TimeMs t) {
  const LocalTime lt = toLocal(t);
  return fromLocal(lt.year, lt.month, 1);
}

int daysInLocalMonth(int year, int month) {
  static const int kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  int y = year + static_cast<int>(floorDiv(month, 12));
  int m = static_cast<int>(month - floorDiv(month, 12) * 12);
  if (m == 1) {
    const bool leap = (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0);
    return leap ? 29 : 28;
  }
  return kDays[m];
}

std::string localDateKey(TimeMs t) {
  const LocalTime lt = toLocal(t);
  char buf[16];
  std::snprintf(buf, sizeof buf, "%04d-%02d-%02d", lt.year, lt.month + 1, lt.day);
  return buf;
}

std::string utcDateKey(TimeMs t) {
  std::tm tm{};
  gmtimeSafe(static_cast<std::time_t>(floorDiv(t, 1000)), tm);
  char buf[16];
  std::snprintf(buf, sizeof buf, "%04d-%02d-%02d", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday);
  return buf;
}

std::string isoWeekKey(TimeMs t) {
  // Port of syncEngine.ts isoWeekKey: UTC date, move to the Thursday of its ISO
  // week; that Thursday's year is the ISO year.
  std::tm tm{};
  gmtimeSafe(static_cast<std::time_t>(floorDiv(t, 1000)), tm);
  int64_t days = daysFromCivil(tm.tm_year + 1900, static_cast<unsigned>(tm.tm_mon + 1), static_cast<unsigned>(tm.tm_mday));
  const int dayNum = (tm.tm_wday + 6) % 7;  // Mon=0..Sun=6
  const int64_t thursday = days - dayNum + 3;
  std::tm th{};
  gmtimeSafe(static_cast<std::time_t>(thursday * 86400), th);
  const int isoYear = th.tm_year + 1900;
  const int64_t jan4 = daysFromCivil(isoYear, 1, 4);
  std::tm j4{};
  gmtimeSafe(static_cast<std::time_t>(jan4 * 86400), j4);
  const int jan4DayNum = (j4.tm_wday + 6) % 7;
  const int64_t firstThursday = jan4 - jan4DayNum + 3;
  const int week = 1 + static_cast<int>((thursday - firstThursday) / 7);
  char buf[16];
  std::snprintf(buf, sizeof buf, "%04d-W%02d", isoYear, week);
  return buf;
}

std::string toIsoString(TimeMs t) {
  const int64_t secs = floorDiv(t, 1000);
  const int ms = static_cast<int>(t - secs * 1000);
  std::tm tm{};
  gmtimeSafe(static_cast<std::time_t>(secs), tm);
  char buf[32];
  std::snprintf(buf, sizeof buf, "%04d-%02d-%02dT%02d:%02d:%02d.%03dZ", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
                tm.tm_hour, tm.tm_min, tm.tm_sec, ms);
  return buf;
}

TimeMs parseIsoString(const std::string& s) {
  int y = 0, mo = 0, d = 0, h = 0, mi = 0;
  double sec = 0;
  if (std::sscanf(s.c_str(), "%d-%d-%d", &y, &mo, &d) != 3) return 0;
  const size_t tpos = s.find_first_of("Tt ");
  int64_t offsetMin = 0;
  if (tpos != std::string::npos) {
    if (std::sscanf(s.c_str() + tpos + 1, "%d:%d:%lf", &h, &mi, &sec) < 2) return 0;
    const size_t zpos = s.find_first_of("Zz+-", tpos + 1);
    if (zpos != std::string::npos && (s[zpos] == '+' || s[zpos] == '-')) {
      int oh = 0, om = 0;
      if (std::sscanf(s.c_str() + zpos + 1, "%d:%d", &oh, &om) >= 1) {
        offsetMin = oh * 60 + om;
        if (s[zpos] == '-') offsetMin = -offsetMin;
      }
    }
  }
  const int64_t days = daysFromCivil(y, static_cast<unsigned>(mo), static_cast<unsigned>(d));
  const int64_t wholeSec = static_cast<int64_t>(sec);
  const int64_t ms = static_cast<int64_t>((sec - static_cast<double>(wholeSec)) * 1000.0 + 0.5);
  return ((days * 86400 + h * 3600 + mi * 60 + wholeSec) - offsetMin * 60) * 1000 + ms;
}

}  // namespace shiba::core
