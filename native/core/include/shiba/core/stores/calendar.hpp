// Calendars and events (src/main/store/calendar.ts). See timers.hpp for the
// conventions. Publishes topics::kCalendarChanged.
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "shiba/core/database.hpp"
#include "shiba/core/models.hpp"

namespace shiba::core {

// The calendar every install has, whether or not an account is ever connected.
// It is added on read when missing (and stored once some write saves the list).
inline constexpr const char* kLocalCalendarId = "local-default";

// "google:<googleId>": stable and account-scoped, so no mapping table is needed.
std::string googleCollectionId(const std::string& googleId);

// ---- Calendars
std::vector<CalendarCollection> listCalendars(Database& db);  // sorted by order
std::optional<CalendarCollection> findCalendar(Database& db, const Id& id);
std::optional<CalendarCollection> createLocalCalendar(Database& db, const std::string& name,
                                                      const std::string& color);

struct CalendarPatch {
  std::optional<std::string> name;  // ignored for Google calendars
  std::optional<std::string> color;
  std::optional<bool> visible;
};
std::optional<CalendarCollection> updateCalendar(Database& db, const Id& id, const CalendarPatch& patch);
// Deletes a local calendar and its events. The default calendar cannot be deleted.
bool deleteLocalCalendar(Database& db, const Id& id, std::string* error = nullptr);

struct RemoteGoogleCalendar {
  std::string googleId;
  std::string name;
  std::string color;
  bool readOnly = false;
  bool primary = false;
};
// Mirror the account's calendar list; local colour/visibility choices survive.
std::vector<CalendarCollection> replaceGoogleCalendars(Database& db, const std::vector<RemoteGoogleCalendar>& remote);

// ---- Events
std::vector<CalendarEvent> listEvents(Database& db);
std::optional<CalendarEvent> findEvent(Database& db, const Id& id);
// error: "Calendar not found: <id>" / "Calendar is read-only: <name>".
std::optional<CalendarEvent> createEvent(Database& db, const CalendarEventFormInput& input,
                                         std::string* error = nullptr);
std::optional<CalendarEvent> updateEvent(Database& db, const Id& id, const CalendarEventFormInput& patch,
                                         std::string* error = nullptr);
// Drag-to-reschedule. Moving a weekly series shifts its weekday list with it.
std::optional<CalendarEvent> moveEvent(Database& db, const Id& id, TimeMs startMs, TimeMs endMs);
bool deleteEvent(Database& db, const Id& id);
bool markEventSynced(Database& db, const Id& id, const std::string& googleEventId,
                     std::optional<TimeMs> googleUpdatedAt);
std::vector<CalendarEvent> listPendingSyncEvents(Database& db);

std::string reminderKey(TimeMs occurrenceStartMs, int minutes);
bool markReminderFired(Database& db, const Id& id, TimeMs occurrenceStartMs, int minutes);

// ---- Google sync

// Upstream instance, already mapped out of Google's JSON shape.
struct GoogleEventInstance {
  std::string googleEventId;
  std::optional<std::string> recurringEventId;
  std::string title;
  std::string description;
  std::string location;
  bool allDay = false;
  TimeMs startMs = 0;
  TimeMs endMs = 0;
  std::vector<int> reminderMinutes;
  std::optional<TimeMs> googleUpdatedAt;
  std::optional<std::string> color;  // Google colorId mapped to a palette key
  bool cancelled = false;
};

// Reconcile one Google calendar's events for a time window: upstream is
// authoritative inside the window, except events with pendingSync and events
// outside the window.
bool applyGoogleSync(Database& db, const Id& calendarId, const std::vector<GoogleEventInstance>& instances,
                     TimeMs windowStartMs, TimeMs windowEndMs);

// Drop every trace of the connected account, leaving local calendars intact.
bool clearGoogleCalendarData(Database& db);

// Persisted Google connection state (never the tokens).
struct StoredGoogleState {
  std::optional<std::string> account;
  std::optional<TimeMs> lastSyncedAt;
};
struct StoredGoogleStatePatch {
  std::optional<std::optional<std::string>> account;
  std::optional<std::optional<TimeMs>> lastSyncedAt;
};
StoredGoogleState getStoredGoogleState(Database& db);
StoredGoogleState setStoredGoogleState(Database& db, const StoredGoogleStatePatch& patch);

// ---- Export / import: Google rows are dropped (their tokens can't come along).
bool restoreCalendarData(Database& db, const std::vector<CalendarCollection>& calendars,
                         const std::vector<CalendarEvent>& events);

}  // namespace shiba::core
