#include "shiba/core/logic/calendar_recurrence.hpp"

#include <algorithm>
#include <cstdio>
#include <set>

#include "logic/js_compat.hpp"
#include "shiba/core/time_util.hpp"

namespace shiba::core {

namespace {

// Hard stops so a malformed or open-ended rule can't spin forever. An unbounded
// daily event started 25 years ago costs ~9k cheap date constructions to walk
// up to today, which is fine; these just bound the pathological cases.
constexpr int kMaxIterations = 20000;
constexpr int kMaxOccurrences = 5000;

constexpr std::array<const char*, 7> kRRuleDays = {"SU", "MO", "TU", "WE", "TH", "FR", "SA"};

CalendarRecurrence normalize(const CalendarRecurrence& r) {
  CalendarRecurrence out;
  out.freq = r.freq;
  out.interval = std::max(1, r.interval == 0 ? 1 : r.interval);
  std::set<int> days;
  for (int d : r.daysOfWeek) {
    if (d >= 0 && d <= 6) days.insert(d);
  }
  out.daysOfWeek.assign(days.begin(), days.end());
  out.count = std::max(0, r.count);
  out.untilMs = r.untilMs;
  return out;
}

int64_t floorDiv(int64_t a, int64_t b) {
  int64_t q = a / b;
  if ((a % b != 0) && ((a < 0) != (b < 0))) --q;
  return q;
}

// Rebuild a timestamp on a different calendar day, keeping the original
// wall-clock time. Going through the local date constructor (rather than adding
// fixed millisecond offsets) is what keeps a 9am event at 9am across a DST
// boundary instead of drifting to 8am or 10am.
TimeMs atSameTimeOfDay(const LocalTime& ref, int year, int month, int day) {
  return fromLocal(year, month, day, ref.hour, ref.minute, ref.second, ref.ms);
}

// Candidate start times in ascending order, ignoring COUNT/UNTIL (the caller
// applies those, because COUNT is measured from the series start rather than
// from the visible window). A hand-written version of the TS generator.
class CandidateStarts {
 public:
  CandidateStarts(const CalendarRecurrence& r, TimeMs startMs)
      : r_(r), startMs_(startMs), start_(toLocal(startMs)) {
    days_ = r_.daysOfWeek.empty() ? std::vector<int>{start_.weekday} : r_.daysOfWeek;
  }

  // Returns false when the generator is exhausted.
  bool next(TimeMs& out) {
    switch (r_.freq) {
      case CalendarRecurrenceFreq::Daily:
        if (i_ >= kMaxIterations) return false;
        out = atSameTimeOfDay(start_, start_.year, start_.month, start_.day + i_ * r_.interval);
        ++i_;
        return true;

      case CalendarRecurrenceFreq::Weekly: {
        // No explicit weekdays means "the day the series starts on". Anchor on
        // the Sunday of the start's own week so BYDAY entries earlier in the
        // week than the start day land on the right dates.
        const int weekAnchor = start_.day - start_.weekday;
        while (true) {
          if (dayIdx_ >= days_.size()) {
            dayIdx_ = 0;
            ++week_;
          }
          if (dayIdx_ == 0 && static_cast<int64_t>(week_) * static_cast<int64_t>(days_.size()) >= kMaxIterations) {
            return false;
          }
          const int day = days_[dayIdx_++];
          const TimeMs candidate =
              atSameTimeOfDay(start_, start_.year, start_.month, weekAnchor + week_ * r_.interval * 7 + day);
          // A BYDAY before the start weekday in week 0 would predate the series.
          if (candidate < startMs_) continue;
          out = candidate;
          return true;
        }
      }

      case CalendarRecurrenceFreq::Monthly:
        while (i_ < kMaxIterations) {
          const int64_t total = static_cast<int64_t>(start_.month) + static_cast<int64_t>(i_) * r_.interval;
          const int year = start_.year + static_cast<int>(floorDiv(total, 12));
          const int month = static_cast<int>(total - floorDiv(total, 12) * 12);
          ++i_;
          // Skip months with no such day — the 31st simply doesn't happen in
          // February, which is also how Google treats BYMONTHDAY.
          if (start_.day > daysInLocalMonth(year, month)) continue;
          out = atSameTimeOfDay(start_, year, month, start_.day);
          return true;
        }
        return false;

      case CalendarRecurrenceFreq::Yearly:
        while (i_ < kMaxIterations) {
          const int year = start_.year + i_ * r_.interval;
          ++i_;
          // Feb 29 only exists in leap years; skip the rest rather than sliding to Mar 1.
          if (daysInLocalMonth(year, start_.month) < start_.day) continue;
          out = atSameTimeOfDay(start_, year, start_.month, start_.day);
          return true;
        }
        return false;
    }
    return false;
  }

 private:
  CalendarRecurrence r_;
  TimeMs startMs_;
  LocalTime start_;
  std::vector<int> days_;
  int i_ = 0;
  int week_ = 0;
  size_t dayIdx_ = 0;
};

CalendarOccurrence makeOccurrence(const Id& id, TimeMs start, TimeMs end) {
  return {id + ":" + std::to_string(start), id, start, end};
}

}  // namespace

CalendarRecurrence emptyCalendarRecurrence(CalendarRecurrenceFreq freq) {
  CalendarRecurrence r;
  r.freq = freq;
  r.interval = 1;
  r.count = 0;
  r.untilMs = std::nullopt;
  return r;
}

std::vector<CalendarOccurrence> expandOccurrences(const RecurringEventRef& event, TimeMs windowStartMs,
                                                  TimeMs windowEndMs) {
  const int64_t duration = std::max<int64_t>(0, event.endMs - event.startMs);
  std::vector<CalendarOccurrence> out;

  if (!event.recurrence) {
    if (event.startMs < windowEndMs && event.startMs + duration > windowStartMs) {
      out.push_back(makeOccurrence(event.id, event.startMs, event.endMs));
    }
    return out;
  }

  const CalendarRecurrence recurrence = normalize(*event.recurrence);
  const TimeMs untilMs = recurrence.untilMs.value_or(js::kPosInf);
  const int maxOccurrences = recurrence.count > 0 ? std::min(recurrence.count, kMaxOccurrences) : kMaxOccurrences;

  int produced = 0;
  CandidateStarts gen(recurrence, event.startMs);
  TimeMs candidate = 0;
  while (gen.next(candidate)) {
    if (produced >= maxOccurrences || candidate > untilMs) break;
    produced++;
    // Candidates ascend, so the first one past the window ends the walk.
    if (candidate >= windowEndMs) break;
    if (candidate + duration > windowStartMs) {
      out.push_back(makeOccurrence(event.id, candidate, candidate + duration));
    }
  }
  return out;
}

Opt<CalendarOccurrence> nextOccurrenceAfter(const RecurringEventRef& event, TimeMs fromMs) {
  if (!event.recurrence) {
    if (event.startMs >= fromMs) return makeOccurrence(event.id, event.startMs, event.endMs);
    return std::nullopt;
  }
  const CalendarRecurrence recurrence = normalize(*event.recurrence);
  const int64_t duration = std::max<int64_t>(0, event.endMs - event.startMs);
  const TimeMs untilMs = recurrence.untilMs.value_or(js::kPosInf);
  const int maxOccurrences = recurrence.count > 0 ? std::min(recurrence.count, kMaxOccurrences) : kMaxOccurrences;

  int produced = 0;
  CandidateStarts gen(recurrence, event.startMs);
  TimeMs candidate = 0;
  while (gen.next(candidate)) {
    if (produced >= maxOccurrences || candidate > untilMs) return std::nullopt;
    produced++;
    if (candidate >= fromMs) return makeOccurrence(event.id, candidate, candidate + duration);
  }
  return std::nullopt;
}

// ---- RRULE conversion (for pushing our events up to Google) ----

namespace {

const char* freqUpper(CalendarRecurrenceFreq f) {
  switch (f) {
    case CalendarRecurrenceFreq::Daily: return "DAILY";
    case CalendarRecurrenceFreq::Weekly: return "WEEKLY";
    case CalendarRecurrenceFreq::Monthly: return "MONTHLY";
    case CalendarRecurrenceFreq::Yearly: return "YEARLY";
  }
  return "WEEKLY";
}

std::string toRRuleUntil(TimeMs ms) {
  // '2026-07-09T08:04:00.000Z' -> '20260709T080400Z'
  std::string iso = toIsoString(ms);
  std::string out;
  for (size_t i = 0; i < iso.size(); ++i) {
    const char c = iso[i];
    if (c == '-' || c == ':') continue;
    if (c == '.' && i + 3 < iso.size()) {
      i += 3;
      continue;
    }
    out += c;
  }
  return out;
}

}  // namespace

std::vector<std::string> toRRuleLines(const Opt<CalendarRecurrence>& recurrenceIn) {
  if (!recurrenceIn) return {};
  const CalendarRecurrence rule = normalize(*recurrenceIn);
  std::string line = std::string("RRULE:FREQ=") + freqUpper(rule.freq);
  if (rule.interval > 1) line += ";INTERVAL=" + std::to_string(rule.interval);
  if (rule.freq == CalendarRecurrenceFreq::Weekly && !rule.daysOfWeek.empty()) {
    line += ";BYDAY=";
    for (size_t i = 0; i < rule.daysOfWeek.size(); ++i) {
      if (i) line += ",";
      line += kRRuleDays[static_cast<size_t>(rule.daysOfWeek[i])];
    }
  }
  // COUNT and UNTIL are mutually exclusive in RFC 5545; COUNT wins here because
  // the form only ever sets one of them.
  if (rule.count > 0) {
    line += ";COUNT=" + std::to_string(rule.count);
  } else if (rule.untilMs) {
    line += ";UNTIL=" + toRRuleUntil(*rule.untilMs);
  }
  return {line};
}

std::string describeCalendarRecurrence(const Opt<CalendarRecurrence>& recurrenceIn) {
  if (!recurrenceIn) return "Does not repeat";
  const CalendarRecurrence rule = normalize(*recurrenceIn);
  const char* singular = "week";
  const char* plural = "weeks";
  switch (rule.freq) {
    case CalendarRecurrenceFreq::Daily: singular = "day"; plural = "days"; break;
    case CalendarRecurrenceFreq::Weekly: singular = "week"; plural = "weeks"; break;
    case CalendarRecurrenceFreq::Monthly: singular = "month"; plural = "months"; break;
    case CalendarRecurrenceFreq::Yearly: singular = "year"; plural = "years"; break;
  }
  std::string text = rule.interval == 1 ? std::string("Every ") + singular
                                        : "Every " + std::to_string(rule.interval) + " " + plural;
  if (rule.freq == CalendarRecurrenceFreq::Weekly && !rule.daysOfWeek.empty()) {
    text += " on ";
    for (size_t i = 0; i < rule.daysOfWeek.size(); ++i) {
      if (i) text += ", ";
      text += kWeekdayShort[static_cast<size_t>(rule.daysOfWeek[i])];
    }
  }
  if (rule.count > 0) {
    text += ", " + std::to_string(rule.count) + " times";
  } else if (rule.untilMs) {
    const LocalTime lt = toLocal(*rule.untilMs);
    char buf[32];
    std::snprintf(buf, sizeof buf, "%d/%d/%d", lt.month + 1, lt.day, lt.year);
    text += std::string(" until ") + buf;
  }
  return text;
}

}  // namespace shiba::core
