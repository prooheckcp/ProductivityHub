#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <map>
#include <set>

#include "infra/text_util.hpp"
#include "shiba/core/events.hpp"
#include "shiba/core/ids.hpp"
#include "shiba/core/stores/calendar.hpp"
#include "shiba/core/time_util.hpp"
#include "storage/rows.hpp"
#include "storage/store_internal.hpp"

namespace shiba::core {
namespace {

constexpr int64_t kDayMs = 24LL * 60 * 60 * 1000;
// How long a fired-reminder record is kept. Long enough that a clock nudge or a
// slow tick can't re-fire a reminder, short enough that the list stays small on
// an event recurring daily for years.
constexpr int64_t kFiredReminderTtlMs = 3LL * 24 * 60 * 60 * 1000;

CalendarCollection defaultLocalCalendar() {
  const TimeMs now = nowMs();
  CalendarCollection c;
  c.id = kLocalCalendarId;
  c.name = "My Calendar";
  c.color = "indigo";
  c.source = CalendarSource::Local;
  c.createdAt = now;
  c.updatedAt = now;
  return c;
}

// Bootstrapping on read (rather than at install time) means a brand-new data
// dir still lands on a working calendar.
std::vector<CalendarCollection> loadCalendars(Database& db) {
  auto stored = rows::selectAll<CalendarCollection>(db);
  const bool hasLocal = std::any_of(stored.begin(), stored.end(),
                                    [](const CalendarCollection& c) { return c.id == kLocalCalendarId; });
  if (!hasLocal) stored.insert(stored.begin(), defaultLocalCalendar());
  return stored;
}

void sortByOrder(std::vector<CalendarCollection>& v) {
  std::stable_sort(v.begin(), v.end(),
                   [](const CalendarCollection& a, const CalendarCollection& b) { return a.order < b.order; });
}

std::optional<CalendarCollection> findCalendarIn(Database& db, const Id& id) {
  for (auto& c : loadCalendars(db)) {
    if (c.id == id) return c;
  }
  return std::nullopt;
}

// [...new Set(xs)].sort((a, b) => a - b)
std::vector<int> uniqueSorted(std::vector<int> xs) {
  std::sort(xs.begin(), xs.end());
  xs.erase(std::unique(xs.begin(), xs.end()), xs.end());
  return xs;
}

// [...new Set(xs)]: first occurrence wins, order kept.
std::vector<std::string> uniqueInOrder(const std::vector<std::string>& xs) {
  std::vector<std::string> out;
  std::set<std::string> seen;
  for (const auto& x : xs) {
    if (seen.insert(x).second) out.push_back(x);
  }
  return out;
}

// Number(s) for the reminder-key prefix: trimmed, '' -> 0, anything not a
// decimal number -> NaN.
double jsNumber(const std::string& s) {
  const std::string t = text::jsTrim(s);
  if (t.empty()) return 0;
  const char* begin = t.c_str();
  char* end = nullptr;
  errno = 0;
  const double v = std::strtod(begin, &end);
  if (end != begin + t.size()) return std::numeric_limits<double>::quiet_NaN();
  return v;
}

void deleteEventsWhere(Database& db, const std::string& where, const std::function<void(Statement&)>& binder) {
  auto st = db.prepare("DELETE FROM calendar_events WHERE " + where);
  binder(st);
  st.run();
}

void applyForm(CalendarEvent& event, const CalendarEventFormInput& input) {
  event.calendarId = input.calendarId;
  event.description = input.description;
  event.location = input.location;
  event.allDay = input.allDay;
  event.startMs = input.startMs;
  event.endMs = std::max(input.startMs, input.endMs);
  event.recurrence = input.recurrence;
  event.reminderMinutes = uniqueSorted(input.reminderMinutes);
  event.color = input.color;
  event.taskIds = uniqueInOrder(input.taskIds);
}

CalendarCollection requireWritableCalendar(Database& db, const Id& id, std::string& error) {
  auto calendar = findCalendarIn(db, id);
  if (!calendar) {
    error = "Calendar not found: " + id;
    throw NotFound(error);
  }
  if (calendar->readOnly) {
    error = "Calendar is read-only: " + calendar->name;
    throw NotFound(error);
  }
  return *calendar;
}

}  // namespace

std::string googleCollectionId(const std::string& googleId) { return "google:" + googleId; }

// ---- Calendars --------------------------------------------------------------------

std::vector<CalendarCollection> listCalendars(Database& db) {
  std::vector<CalendarCollection> out;
  db.read([&] { out = loadCalendars(db); });
  sortByOrder(out);
  return out;
}

std::optional<CalendarCollection> findCalendar(Database& db, const Id& id) {
  std::optional<CalendarCollection> out;
  db.read([&] { out = findCalendarIn(db, id); });
  return out;
}

std::optional<CalendarCollection> createLocalCalendar(Database& db, const std::string& name, const std::string& color) {
  std::optional<CalendarCollection> out;
  db.transaction([&] {
    auto calendars = loadCalendars(db);
    const TimeMs now = nowMs();
    CalendarCollection c;
    c.id = newId();
    const std::string trimmed = text::jsTrim(name);
    c.name = trimmed.empty() ? "Untitled calendar" : trimmed;
    c.color = color;
    c.source = CalendarSource::Local;
    c.order = static_cast<int>(calendars.size());
    c.createdAt = now;
    c.updatedAt = now;
    calendars.push_back(c);
    rows::replaceAll(db, calendars);
    out = c;
    db.notify(topics::kCalendarChanged);
  });
  return out;
}

std::optional<CalendarCollection> updateCalendar(Database& db, const Id& id, const CalendarPatch& patch) {
  std::optional<CalendarCollection> out;
  db.transaction([&] {
    auto calendars = loadCalendars(db);
    auto it = std::find_if(calendars.begin(), calendars.end(), [&](const CalendarCollection& c) { return c.id == id; });
    if (it == calendars.end()) throw NotFound("Calendar not found: " + id);
    // A Google calendar's name lives upstream: renaming it locally would silently
    // diverge on the next sync, so only the colour and visibility are ours.
    if (patch.name && it->source == CalendarSource::Local) {
      const std::string trimmed = text::jsTrim(*patch.name);
      if (!trimmed.empty()) it->name = trimmed;
    }
    if (patch.color) it->color = *patch.color;
    if (patch.visible) it->visible = *patch.visible;
    it->updatedAt = nowMs();
    rows::replaceAll(db, calendars);
    out = *it;
    db.notify(topics::kCalendarChanged);
  });
  return out;
}

bool deleteLocalCalendar(Database& db, const Id& id, std::string* error) {
  std::string err;
  const bool ok = db.transaction([&] {
    if (id == kLocalCalendarId) {
      err = "The default calendar cannot be deleted";
      throw NotFound(err);
    }
    auto calendar = findCalendarIn(db, id);
    if (!calendar || calendar->source != CalendarSource::Local) {
      err = "Not a local calendar: " + id;
      throw NotFound(err);
    }
    auto calendars = loadCalendars(db);
    calendars.erase(std::remove_if(calendars.begin(), calendars.end(),
                                   [&](const CalendarCollection& c) { return c.id == id; }),
                    calendars.end());
    rows::replaceAll(db, calendars);
    deleteEventsWhere(db, "calendar_id = ?1", [&](Statement& st) { st.bind(1, id); });
    db.notify(topics::kCalendarChanged);
  });
  if (!ok && error) *error = err.empty() ? db.lastError() : err;
  return ok;
}

std::vector<CalendarCollection> replaceGoogleCalendars(Database& db, const std::vector<RemoteGoogleCalendar>& remote) {
  std::vector<CalendarCollection> kept;
  db.transaction([&] {
    auto calendars = loadCalendars(db);
    const TimeMs now = nowMs();
    std::set<std::string> seen;
    for (size_t index = 0; index < remote.size(); ++index) {
      const auto& entry = remote[index];
      const std::string id = googleCollectionId(entry.googleId);
      seen.insert(id);
      auto it = std::find_if(calendars.begin(), calendars.end(), [&](const CalendarCollection& c) { return c.id == id; });
      if (it != calendars.end()) {
        it->name = entry.name;
        it->readOnly = entry.readOnly;
        it->primary = entry.primary;
        it->updatedAt = now;
      } else {
        CalendarCollection c;
        c.id = id;
        c.googleId = entry.googleId;
        c.name = entry.name;
        c.color = entry.color;
        c.visible = true;
        c.readOnly = entry.readOnly;
        c.primary = entry.primary;
        c.source = CalendarSource::Google;
        c.order = 100 + static_cast<int>(index);  // Google calendars sort after local ones.
        c.createdAt = now;
        c.updatedAt = now;
        calendars.push_back(std::move(c));
      }
    }
    // A calendar the user unsubscribed from upstream shouldn't linger here.
    std::vector<std::string> dropped;
    kept.clear();
    for (auto& c : calendars) {
      if (c.source == CalendarSource::Google && !seen.count(c.id)) dropped.push_back(c.id);
      else kept.push_back(c);
    }
    rows::replaceAll(db, kept);
    for (const auto& id : dropped) deleteEventsWhere(db, "calendar_id = ?1", [&](Statement& st) { st.bind(1, id); });
    db.notify(topics::kCalendarChanged);
  });
  sortByOrder(kept);
  return kept;
}

// ---- Events -----------------------------------------------------------------------

std::vector<CalendarEvent> listEvents(Database& db) {
  std::vector<CalendarEvent> out;
  db.read([&] { out = rows::selectAll<CalendarEvent>(db); });
  return out;
}

std::optional<CalendarEvent> findEvent(Database& db, const Id& id) {
  std::optional<CalendarEvent> out;
  db.read([&] { out = rows::findById<CalendarEvent>(db, id); });
  return out;
}

std::optional<CalendarEvent> createEvent(Database& db, const CalendarEventFormInput& input, std::string* error) {
  std::optional<CalendarEvent> out;
  std::string err;
  db.transaction([&] {
    const CalendarCollection calendar = requireWritableCalendar(db, input.calendarId, err);
    const TimeMs now = nowMs();
    CalendarEvent e;
    e.id = newId();
    e.source = calendar.source;
    const std::string title = text::jsTrim(input.title);
    e.title = title.empty() ? "Untitled event" : title;
    applyForm(e, input);
    // Events on a Google calendar start out un-pushed; the caller pushes and then
    // calls markEventSynced. If that push fails they stay pending and get retried.
    e.pendingSync = calendar.source == CalendarSource::Google;
    e.createdAt = now;
    e.updatedAt = now;
    rows::insert(db, e);
    out = e;
    db.notify(topics::kCalendarChanged);
  });
  if (!out && error) *error = err.empty() ? db.lastError() : err;
  return out;
}

std::optional<CalendarEvent> updateEvent(Database& db, const Id& id, const CalendarEventFormInput& patch,
                                         std::string* error) {
  std::optional<CalendarEvent> out;
  std::string err;
  db.transaction([&] {
    CalendarEvent e = rows::mustFindById<CalendarEvent>(db, id, "Calendar event");
    const CalendarCollection target = requireWritableCalendar(db, patch.calendarId, err);
    const bool startMoved = e.startMs != patch.startMs;
    const std::string title = text::jsTrim(patch.title);
    if (!title.empty()) e.title = title;
    applyForm(e, patch);
    // Reminders are keyed by occurrence start, so moving the event makes the old
    // "already notified" record meaningless.
    if (startMoved) e.firedReminders.clear();
    if (e.googleEventId || target.source == CalendarSource::Google) e.pendingSync = true;
    e.updatedAt = nowMs();
    rows::update(db, e);
    out = e;
    db.notify(topics::kCalendarChanged);
  });
  if (!out && error) *error = err.empty() ? db.lastError() : err;
  return out;
}

std::optional<CalendarEvent> moveEvent(Database& db, const Id& id, TimeMs startMs, TimeMs endMs) {
  std::optional<CalendarEvent> out;
  db.transaction([&] {
    CalendarEvent e = rows::mustFindById<CalendarEvent>(db, id, "Calendar event");
    // Dragging a repeating event moves the whole series; a weekly rule pinned to
    // particular weekdays has to move with it or the event snaps straight back.
    const int64_t dayShift =
        internal::jsRound(static_cast<double>(startOfLocalDay(startMs) - startOfLocalDay(e.startMs)) / kDayMs);
    if (e.recurrence && e.recurrence->freq == CalendarRecurrenceFreq::Weekly && !e.recurrence->daysOfWeek.empty() &&
        dayShift != 0) {
      std::vector<int> days;
      for (int d : e.recurrence->daysOfWeek) days.push_back(static_cast<int>((((d + dayShift) % 7) + 7) % 7));
      e.recurrence->daysOfWeek = uniqueSorted(days);
    }
    e.startMs = startMs;
    e.endMs = std::max(startMs, endMs);
    e.firedReminders.clear();
    if (e.googleEventId) e.pendingSync = true;
    e.updatedAt = nowMs();
    rows::update(db, e);
    out = e;
    db.notify(topics::kCalendarChanged);
  });
  return out;
}

bool deleteEvent(Database& db, const Id& id) {
  return db.transaction([&] {
    rows::deleteById<CalendarEvent>(db, id);
    db.notify(topics::kCalendarChanged);
  });
}

bool markEventSynced(Database& db, const Id& id, const std::string& googleEventId,
                     std::optional<TimeMs> googleUpdatedAt) {
  return db.transaction([&] {
    auto e = rows::findById<CalendarEvent>(db, id);
    if (!e) return;
    e->googleEventId = googleEventId;
    e->googleUpdatedAt = googleUpdatedAt;
    e->pendingSync = false;
    rows::update(db, *e);
    db.notify(topics::kCalendarChanged);
  });
}

std::vector<CalendarEvent> listPendingSyncEvents(Database& db) {
  std::vector<CalendarEvent> out;
  db.read([&] { out = rows::select<CalendarEvent>(db, "WHERE pending_sync = 1 ORDER BY seq", [](Statement&) {}); });
  return out;
}

std::string reminderKey(TimeMs occurrenceStartMs, int minutes) {
  return std::to_string(occurrenceStartMs) + ":" + std::to_string(minutes);
}

bool markReminderFired(Database& db, const Id& id, TimeMs occurrenceStartMs, int minutes) {
  return db.transaction([&] {
    auto e = rows::findById<CalendarEvent>(db, id);
    if (!e) return;
    const std::string key = reminderKey(occurrenceStartMs, minutes);
    if (std::find(e->firedReminders.begin(), e->firedReminders.end(), key) != e->firedReminders.end()) return;
    const double cutoff = static_cast<double>(nowMs() - kFiredReminderTtlMs);
    // The cutoff is applied to the incoming key too, so "every entry is within
    // the TTL" actually holds.
    std::vector<std::string> next;
    auto keep = [&](const std::string& entry) {
      const double start = jsNumber(entry.substr(0, entry.find(':')));
      if (start >= cutoff) next.push_back(entry);  // NaN compares false
    };
    for (const auto& entry : e->firedReminders) keep(entry);
    keep(key);
    e->firedReminders = std::move(next);
    rows::update(db, *e);
    db.notify(topics::kCalendarChanged);
  });
}

// ---- Google sync ------------------------------------------------------------------

bool applyGoogleSync(Database& db, const Id& calendarId, const std::vector<GoogleEventInstance>& instances,
                     TimeMs windowStartMs, TimeMs windowEndMs) {
  return db.transaction([&] {
    // Only this calendar's rows can change; everything else is left untouched.
    auto events = rows::select<CalendarEvent>(db, "WHERE calendar_id = ?1 ORDER BY seq",
                                              [&](Statement& st) { st.bind(1, calendarId); });
    const TimeMs now = nowMs();
    std::map<std::string, size_t> byGoogleId;  // later rows win, like Map.set
    for (size_t i = 0; i < events.size(); ++i) {
      if (events[i].googleEventId && !events[i].googleEventId->empty()) byGoogleId[*events[i].googleEventId] = i;
    }
    std::set<std::string> seen;
    for (const auto& inst : instances) {
      if (inst.cancelled) continue;
      seen.insert(inst.googleEventId);
      auto found = byGoogleId.find(inst.googleEventId);
      if (found != byGoogleId.end()) {
        CalendarEvent& existing = events[found->second];
        // A local edit waiting to be pushed wins until the push resolves it.
        if (existing.pendingSync) continue;
        const bool startMoved = existing.startMs != inst.startMs;
        existing.title = inst.title;
        existing.description = inst.description;
        existing.location = inst.location;
        existing.allDay = inst.allDay;
        existing.startMs = inst.startMs;
        existing.endMs = inst.endMs;
        existing.recurringEventId = inst.recurringEventId;
        existing.reminderMinutes = inst.reminderMinutes;
        existing.googleUpdatedAt = inst.googleUpdatedAt;
        if (inst.color) existing.color = inst.color;
        if (startMoved) existing.firedReminders.clear();
        existing.updatedAt = now;
        rows::update(db, existing);
      } else {
        CalendarEvent e;
        e.id = newId();
        e.calendarId = calendarId;
        e.source = CalendarSource::Google;
        e.googleEventId = inst.googleEventId;
        e.recurringEventId = inst.recurringEventId;
        e.title = inst.title;
        e.description = inst.description;
        e.location = inst.location;
        e.allDay = inst.allDay;
        e.startMs = inst.startMs;
        e.endMs = inst.endMs;
        // Instances arrive pre-expanded from Google, so each row is a one-off.
        e.reminderMinutes = inst.reminderMinutes;
        e.color = inst.color;
        e.pendingSync = false;
        e.googleUpdatedAt = inst.googleUpdatedAt;
        e.createdAt = now;
        e.updatedAt = now;
        rows::insert(db, e);
      }
    }
    for (const auto& e : events) {
      if (e.source != CalendarSource::Google) continue;
      if (e.pendingSync) continue;
      if (!e.googleEventId || e.googleEventId->empty()) continue;
      if (seen.count(*e.googleEventId)) continue;
      // Only prune what this sync actually covered.
      const bool overlapsWindow = e.startMs < windowEndMs && e.endMs > windowStartMs;
      if (overlapsWindow) rows::deleteById<CalendarEvent>(db, e.id);
    }
    db.notify(topics::kCalendarChanged);
  });
}

bool clearGoogleCalendarData(Database& db) {
  return db.transaction([&] {
    auto calendars = loadCalendars(db);
    calendars.erase(std::remove_if(calendars.begin(), calendars.end(),
                                   [](const CalendarCollection& c) { return c.source == CalendarSource::Google; }),
                    calendars.end());
    rows::replaceAll(db, calendars);
    deleteEventsWhere(db, "source = 'google'", [](Statement&) {});
    rows::kvSet(db, rows::kKvGoogleCalendar, R"({"account":null,"lastSyncedAt":null})");
    db.notify(topics::kCalendarChanged);
  });
}

namespace {

StoredGoogleState parseStoredGoogleState(const std::optional<std::string>& raw) {
  StoredGoogleState s;
  if (!raw) return s;
  auto j = nlohmann::json::parse(*raw, nullptr, false);
  if (!j.is_object()) return s;
  if (j.contains("account") && j["account"].is_string()) s.account = j["account"].get<std::string>();
  if (j.contains("lastSyncedAt") && j["lastSyncedAt"].is_number()) {
    s.lastSyncedAt = internal::jsRound(j["lastSyncedAt"].get<double>());
  }
  return s;
}

std::string storedGoogleStateText(const StoredGoogleState& s) {
  nlohmann::ordered_json j;
  j["account"] = s.account ? nlohmann::ordered_json(*s.account) : nlohmann::ordered_json(nullptr);
  j["lastSyncedAt"] = s.lastSyncedAt ? nlohmann::ordered_json(*s.lastSyncedAt) : nlohmann::ordered_json(nullptr);
  return j.dump();
}

}  // namespace

StoredGoogleState getStoredGoogleState(Database& db) {
  StoredGoogleState out;
  db.read([&] { out = parseStoredGoogleState(rows::kvGet(db, rows::kKvGoogleCalendar)); });
  return out;
}

StoredGoogleState setStoredGoogleState(Database& db, const StoredGoogleStatePatch& patch) {
  StoredGoogleState out;
  db.transaction([&] {
    out = parseStoredGoogleState(rows::kvGet(db, rows::kKvGoogleCalendar));
    if (patch.account) out.account = *patch.account;
    if (patch.lastSyncedAt) out.lastSyncedAt = *patch.lastSyncedAt;
    rows::kvSet(db, rows::kKvGoogleCalendar, storedGoogleStateText(out));
    db.notify(topics::kCalendarChanged);
  });
  return out;
}

// ---- Export / import --------------------------------------------------------------

bool restoreCalendarData(Database& db, const std::vector<CalendarCollection>& calendars,
                         const std::vector<CalendarEvent>& events) {
  // A bundle from another machine can carry Google rows, but its tokens can't
  // come with it. Local calendars are the portable part.
  std::vector<CalendarCollection> localCalendars;
  for (const auto& c : calendars)
    if (c.source != CalendarSource::Google) localCalendars.push_back(c);
  std::vector<CalendarEvent> localEvents;
  for (const auto& e : events)
    if (e.source != CalendarSource::Google) localEvents.push_back(e);
  return db.transaction([&] {
    rows::replaceAll(db, localCalendars);
    rows::replaceAll(db, localEvents);
    db.notify(topics::kCalendarChanged);
  });
}

}  // namespace shiba::core
