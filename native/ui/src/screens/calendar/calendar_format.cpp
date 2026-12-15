#include "calendar_format.hpp"

#include <array>
#include <cmath>
#include <cstdio>

#include "shiba/ui/i18n.hpp"

namespace shiba::ui::calendar {
namespace {

using core::LocalTime;
using core::toLocal;
namespace cg = core::calgrid;

enum class Lang { En, Ja, Zh, Pt, Es };

Lang lang() {
  const std::string& code = currentLanguage();
  if (code == "ja") return Lang::Ja;
  if (code == "zh") return Lang::Zh;
  if (code == "pt") return Lang::Pt;
  if (code == "es") return Lang::Es;
  return Lang::En;
}

constexpr std::array<const char*, 12> kEnMonths = {"January", "February", "March",     "April",   "May",      "June",
                                                   "July",    "August",   "September", "October", "November", "December"};
constexpr std::array<const char*, 12> kEnMonthsShort = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                                        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
constexpr std::array<const char*, 12> kPtMonths = {"janeiro", "fevereiro", "março",    "abril",   "maio",     "junho",
                                                   "julho",   "agosto",    "setembro", "outubro", "novembro", "dezembro"};
constexpr std::array<const char*, 12> kPtMonthsShort = {"jan.", "fev.", "mar.", "abr.", "mai.", "jun.",
                                                        "jul.", "ago.", "set.", "out.", "nov.", "dez."};
constexpr std::array<const char*, 12> kEsMonths = {"enero", "febrero", "marzo",      "abril",   "mayo",      "junio",
                                                   "julio", "agosto",  "septiembre", "octubre", "noviembre", "diciembre"};
constexpr std::array<const char*, 12> kEsMonthsShort = {"ene", "feb", "mar", "abr", "may", "jun",
                                                        "jul", "ago", "sept", "oct", "nov", "dic"};

constexpr std::array<const char*, 7> kEnDays = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
constexpr std::array<const char*, 7> kEnDaysShort = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
constexpr std::array<const char*, 7> kJaDays = {"日曜日", "月曜日", "火曜日", "水曜日", "木曜日", "金曜日", "土曜日"};
constexpr std::array<const char*, 7> kJaDaysShort = {"日", "月", "火", "水", "木", "金", "土"};
constexpr std::array<const char*, 7> kZhDays = {"星期日", "星期一", "星期二", "星期三", "星期四", "星期五", "星期六"};
constexpr std::array<const char*, 7> kZhDaysShort = {"周日", "周一", "周二", "周三", "周四", "周五", "周六"};
constexpr std::array<const char*, 7> kPtDays = {"domingo",      "segunda-feira", "terça-feira", "quarta-feira",
                                                "quinta-feira", "sexta-feira",   "sábado"};
constexpr std::array<const char*, 7> kPtDaysShort = {"dom.", "seg.", "ter.", "qua.", "qui.", "sex.", "sáb."};
constexpr std::array<const char*, 7> kEsDays = {"domingo", "lunes", "martes", "miércoles", "jueves", "viernes", "sábado"};
constexpr std::array<const char*, 7> kEsDaysShort = {"dom", "lun", "mar", "mié", "jue", "vie", "sáb"};

std::string str(int n) { return std::to_string(n); }

std::string pad2(int n) {
  char buf[8];
  std::snprintf(buf, sizeof buf, "%02d", n);
  return buf;
}

const char* weekdayLong(const LocalTime& d) {
  switch (lang()) {
    case Lang::Ja: return kJaDays[d.weekday];
    case Lang::Zh: return kZhDays[d.weekday];
    case Lang::Pt: return kPtDays[d.weekday];
    case Lang::Es: return kEsDays[d.weekday];
    case Lang::En: break;
  }
  return kEnDays[d.weekday];
}

// {month: 'long', year: 'numeric'}
std::string monthYear(const LocalTime& d) {
  switch (lang()) {
    case Lang::Ja:
    case Lang::Zh: return str(d.year) + "年" + str(d.month + 1) + "月";
    case Lang::Pt: return std::string(kPtMonths[d.month]) + " de " + str(d.year);
    case Lang::Es: return std::string(kEsMonths[d.month]) + " de " + str(d.year);
    case Lang::En: break;
  }
  return std::string(kEnMonths[d.month]) + " " + str(d.year);
}

// {weekday: 'long', month: 'long', day: 'numeric', year: 'numeric'}
std::string fullDate(const LocalTime& d) {
  switch (lang()) {
    case Lang::Ja:
    case Lang::Zh: return str(d.year) + "年" + str(d.month + 1) + "月" + str(d.day) + "日" + weekdayLong(d);
    case Lang::Pt:
      return std::string(weekdayLong(d)) + ", " + str(d.day) + " de " + kPtMonths[d.month] + " de " + str(d.year);
    case Lang::Es:
      return std::string(weekdayLong(d)) + ", " + str(d.day) + " de " + kEsMonths[d.month] + " de " + str(d.year);
    case Lang::En: break;
  }
  return std::string(weekdayLong(d)) + ", " + kEnMonths[d.month] + " " + str(d.day) + ", " + str(d.year);
}

// {month: 'long', day: 'numeric'}
std::string monthDayLong(const LocalTime& d) {
  switch (lang()) {
    case Lang::Ja:
    case Lang::Zh: return str(d.month + 1) + "月" + str(d.day) + "日";
    case Lang::Pt: return str(d.day) + " de " + kPtMonths[d.month];
    case Lang::Es: return str(d.day) + " de " + kEsMonths[d.month];
    case Lang::En: break;
  }
  return std::string(kEnMonths[d.month]) + " " + str(d.day);
}

// {month: 'short', day: 'numeric'}
std::string monthDayShort(const LocalTime& d) {
  switch (lang()) {
    case Lang::Ja:
    case Lang::Zh: return str(d.month + 1) + "月" + str(d.day) + "日";
    case Lang::Pt: return str(d.day) + " de " + kPtMonthsShort[d.month];
    case Lang::Es: return str(d.day) + " " + kEsMonthsShort[d.month];
    case Lang::En: break;
  }
  return std::string(kEnMonthsShort[d.month]) + " " + str(d.day);
}

// {month: 'short', day: 'numeric', year: 'numeric'}
std::string monthDayShortYear(const LocalTime& d) {
  switch (lang()) {
    case Lang::Ja:
    case Lang::Zh: return str(d.year) + "年" + str(d.month + 1) + "月" + str(d.day) + "日";
    case Lang::Pt: return str(d.day) + " de " + kPtMonthsShort[d.month] + " de " + str(d.year);
    case Lang::Es: return str(d.day) + " " + kEsMonthsShort[d.month] + " " + str(d.year);
    case Lang::En: break;
  }
  return std::string(kEnMonthsShort[d.month]) + " " + str(d.day) + ", " + str(d.year);
}

// {weekday: 'long', month: 'long', day: 'numeric'}
std::string weekdayMonthDay(const LocalTime& d) {
  switch (lang()) {
    case Lang::Ja:
    case Lang::Zh: return str(d.month + 1) + "月" + str(d.day) + "日" + weekdayLong(d);
    case Lang::Pt:
    case Lang::Es: return std::string(weekdayLong(d)) + ", " + monthDayLong(d);
    case Lang::En: break;
  }
  return std::string(weekdayLong(d)) + ", " + monthDayLong(d);
}

std::string hm(int hour, int minute) {
  if (lang() == Lang::En) {
    const int h12 = hour % 12 == 0 ? 12 : hour % 12;
    return str(h12) + ":" + pad2(minute) + (hour < 12 ? " AM" : " PM");
  }
  return str(hour) + ":" + pad2(minute);
}

std::string hourOnly(int hour) {
  switch (lang()) {
    case Lang::Ja: return str(hour) + "時";
    case Lang::Zh: return str(hour) + "时";
    case Lang::Pt:
    case Lang::Es: return str(hour);
    case Lang::En: break;
  }
  const int h12 = hour % 12 == 0 ? 12 : hour % 12;
  return str(h12) + (hour < 12 ? " AM" : " PM");
}

}  // namespace

std::string formatTime(TimeMs ms) {
  const LocalTime d = toLocal(ms);
  return hm(d.hour, d.minute);
}

std::string formatTimeCompact(TimeMs ms) {
  const LocalTime d = toLocal(ms);
  return d.minute == 0 ? hourOnly(d.hour) : hm(d.hour, d.minute);
}

std::string hourLabel(int hour) { return hour == 0 ? std::string() : hourOnly(hour); }

std::string weekdayShort(TimeMs ms) {
  const LocalTime d = toLocal(ms);
  switch (lang()) {
    case Lang::Ja: return kJaDaysShort[d.weekday];
    case Lang::Zh: return kZhDaysShort[d.weekday];
    case Lang::Pt: return kPtDaysShort[d.weekday];
    case Lang::Es: return kEsDaysShort[d.weekday];
    case Lang::En: break;
  }
  return kEnDaysShort[d.weekday];
}

std::string formatViewTitle(CalendarViewMode view, TimeMs anchorMs) {
  const LocalTime date = toLocal(anchorMs);
  if (view == CalendarViewMode::Month) return monthYear(date);
  if (view == CalendarViewMode::Day) return fullDate(date);
  const TimeMs start = view == CalendarViewMode::Week ? cg::startOfWeek(anchorMs) : cg::startOfDay(anchorMs);
  const TimeMs end = view == CalendarViewMode::Week ? cg::addDays(start, 6) : cg::addDays(start, 29);
  const LocalTime s = toLocal(start);
  const LocalTime e = toLocal(end);
  const bool sameMonth = s.month == e.month && s.year == e.year;
  if (sameMonth) return monthDayLong(s) + " – " + str(e.day) + ", " + str(e.year);
  return monthDayShort(s) + " – " + monthDayShortYear(e);
}

std::string formatDayHeading(TimeMs ms, TimeMs now) {
  const LocalTime date = toLocal(ms);
  if (cg::isToday(ms, now)) return "Today · " + weekdayMonthDay(date);
  return weekdayMonthDay(date);
}

std::string formatNumericDate(TimeMs ms) {
  const LocalTime d = toLocal(ms);
  switch (lang()) {
    case Lang::Ja:
    case Lang::Zh: return str(d.year) + "/" + str(d.month + 1) + "/" + str(d.day);
    case Lang::Pt: return pad2(d.day) + "/" + pad2(d.month + 1) + "/" + str(d.year);
    case Lang::Es: return str(d.day) + "/" + str(d.month + 1) + "/" + str(d.year);
    case Lang::En: break;
  }
  return str(d.month + 1) + "/" + str(d.day) + "/" + str(d.year);
}

std::string formatLastSynced(std::optional<TimeMs> ms, TimeMs now) {
  if (!ms) return "Never synced";
  const double elapsed = static_cast<double>(now - *ms);
  // Math.round, which rounds .5 up.
  auto jsRound = [](double v) { return static_cast<long long>(std::floor(v + 0.5)); };
  if (elapsed < 60'000) return "Synced just now";
  if (elapsed < 3'600'000) return "Synced " + std::to_string(jsRound(elapsed / 60'000)) + " min ago";
  if (elapsed < 86'400'000) return "Synced " + std::to_string(jsRound(elapsed / 3'600'000)) + "h ago";
  return "Synced " + formatNumericDate(*ms);
}

std::string dateInputDisplay(int year, int month0, int day) {
  switch (lang()) {
    case Lang::Ja:
    case Lang::Zh: return str(year) + "/" + pad2(month0 + 1) + "/" + pad2(day);
    case Lang::Pt:
    case Lang::Es: return pad2(day) + "/" + pad2(month0 + 1) + "/" + str(year);
    case Lang::En: break;
  }
  return pad2(month0 + 1) + "/" + pad2(day) + "/" + str(year);
}

std::string dateInputPlaceholder() {
  switch (lang()) {
    case Lang::Ja: return "年/月/日";
    case Lang::Zh: return "年/月/日";
    case Lang::Pt: return "dd/mm/aaaa";
    case Lang::Es: return "dd/mm/aaaa";
    case Lang::En: break;
  }
  return "mm/dd/yyyy";
}

std::string timeInputDisplay(int hour, int minute) {
  if (lang() == Lang::En) {
    const int h12 = hour % 12 == 0 ? 12 : hour % 12;
    return pad2(h12) + ":" + pad2(minute) + (hour < 12 ? " AM" : " PM");
  }
  return pad2(hour) + ":" + pad2(minute);
}

}  // namespace shiba::ui::calendar
