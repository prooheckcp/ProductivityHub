#include "use_calendar.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <limits>
#include <thread>

#include "shiba/core/events.hpp"
#include "shiba/core/main_queue.hpp"
#include "shiba/core/stores/clock.hpp"
#include "shiba/core/stores/todo.hpp"
#include "shiba/net/google_calendar.hpp"
#include "shiba/ui/app_context.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/services.hpp"

namespace shiba::ui::calendar {
namespace {

// A sync covers a fixed window (see main/calendarWindow.ts). Navigating outside
// it has to ask for that span explicitly, or the month would render empty with
// no explanation. Padded by a month either side so scrolling near the edge
// doesn't re-sync on every step.
constexpr TimeMs kWindowPadMs = 30LL * 24 * 60 * 60 * 1000;

// main/calendarWindow.ts defaultSyncWindow()
constexpr TimeMs kMonthMs = 30LL * 24 * 60 * 60 * 1000;
SyncedRange defaultSyncWindow() {
  const TimeMs now = core::nowMs();
  return {now - 6 * kMonthMs, now + 12 * kMonthMs};
}

std::atomic<bool> g_calendarDirty{true};
std::atomic<bool> g_todoDirty{true};
std::atomic<bool> g_clockDirty{true};
std::atomic<bool> g_googleDirty{true};

void post(std::function<void()> fn) { core::MainQueue::instance().post(std::move(fn)); }

net::GoogleCalendarClient* client() { return services().google; }

// Runs `work` on a detached worker thread (network calls block).
void runWorker(std::function<void()> work) { std::thread(std::move(work)).detach(); }

}  // namespace

CalendarModel& CalendarModel::get() {
  static CalendarModel model;
  return model;
}

CalendarModel::CalendarModel() {
  auto& bus = core::EventBus::instance();
  // Handlers run on the publishing thread: only flag, the next frame reloads.
  bus.subscribe(core::topics::kCalendarChanged, [](const nlohmann::json&) {
    g_calendarDirty = true;
    g_googleDirty = true;
  });
  bus.subscribe(core::topics::kTodoChanged, [](const nlohmann::json&) { g_todoDirty = true; });
  bus.subscribe(core::topics::kClockChanged, [](const nlohmann::json&) { g_clockDirty = true; });
  bus.subscribe(core::topics::kIdentityChanged, [](const nlohmann::json&) {
    g_calendarDirty = true;
    g_todoDirty = true;
    g_clockDirty = true;
    g_googleDirty = true;
  });
}

bool CalendarModel::googleAvailable() const { return client() != nullptr; }

void CalendarModel::touch() {
  ++version_;
  writable_.clear();
  for (const CalendarCollection& c : calendars_)
    if (!c.readOnly) writable_.push_back(c);
  requestRedraw();
}

void CalendarModel::reload() {
  auto db = app().db();
  bool changed = false;
  if (g_calendarDirty.exchange(false)) {
    if (db) {
      calendars_ = core::listCalendars(*db);
      events_ = core::listEvents(*db);
    } else {
      calendars_.clear();
      events_.clear();
    }
    changed = true;
  }
  if (g_todoDirty.exchange(false)) {
    if (db) {
      tasks_ = core::listTasks(*db);
      categories_ = core::listCategories(*db);
    } else {
      tasks_.clear();
      categories_.clear();
    }
    changed = true;
  }
  if (g_clockDirty.exchange(false)) {
    if (db)
      alarms_ = core::listAlarms(*db);
    else
      alarms_.clear();
    changed = true;
  }
  if (changed) {
    loading_ = false;
    touch();
  }
}

void CalendarModel::refreshGoogleState() {
  net::GoogleCalendarClient* c = client();
  lastGoogleClient_ = c;
  if (!c) {
    google_.reset();
    return;
  }
  runWorker([c] {
    GoogleCalendarState state = c->getState();
    post([c, state] {
      CalendarModel& m = CalendarModel::get();
      if (client() != c) return;
      // A sync started here keeps its "Syncing…" until its own result lands.
      const bool localSync = m.google_ && m.google_->syncingSince && !state.syncingSince;
      m.google_ = state;
      if (localSync) m.google_->syncingSince = core::nowMs();
      requestRedraw();
    });
  });
}

void CalendarModel::frame(TimeMs windowStartMs, TimeMs windowEndMs) {
  windowStartMs_ = windowStartMs;
  windowEndMs_ = windowEndMs;
  reload();
  if (client() != lastGoogleClient_) g_googleDirty = true;
  if (g_googleDirty.exchange(false)) refreshGoogleState();

  // Widen the synced range when the user navigates past what's been fetched.
  if (!google_ || google_->status != GoogleCalendarStatus::Connected) return;
  if (syncedRange_ && windowStartMs >= syncedRange_->startMs && windowEndMs <= syncedRange_->endMs) return;
  const TimeMs startMs = std::min(windowStartMs - kWindowPadMs,
                                  syncedRange_ ? syncedRange_->startMs : std::numeric_limits<TimeMs>::max());
  const TimeMs endMs = std::max(windowEndMs + kWindowPadMs,
                                syncedRange_ ? syncedRange_->endMs : std::numeric_limits<TimeMs>::min());
  syncedRange_ = SyncedRange{startMs, endMs};
  runSync(startMs, endMs);
}

const CalendarEvent* CalendarModel::findEvent(const Id& id) const {
  for (const CalendarEvent& e : events_)
    if (e.id == id) return &e;
  return nullptr;
}

void CalendarModel::runSync(TimeMs startMs, TimeMs endMs) {
  net::GoogleCalendarClient* c = client();
  if (!c) return;
  if (google_) google_->syncingSince = core::nowMs();
  requestRedraw();
  runWorker([c, startMs, endMs] {
    GoogleCalendarState state = c->sync(startMs, endMs);
    post([c, state] {
      CalendarModel& m = CalendarModel::get();
      if (client() != c) return;
      m.google_ = state;
      if (state.message) m.error_ = *state.message;
      g_calendarDirty = true;
      requestRedraw();
    });
  });
}

// ipc.ts pushIfGoogle(): when an event belongs to a Google calendar the write
// is mirrored upstream immediately; if that fails (offline, transient error)
// the event keeps its `pendingSync` flag and the next sync flushes it.
void CalendarModel::pushIfGoogle(const Id& eventId) {
  net::GoogleCalendarClient* c = client();
  auto db = app().db();
  if (!c || !db) return;
  runWorker([c, db, eventId] {
    const auto event = core::findEvent(*db, eventId);
    if (!event || !event->pendingSync || !c->isConnected()) return;
    const auto cal = core::findCalendar(*db, event->calendarId);
    if (!cal || !cal->googleId || cal->readOnly) return;
    const net::GoogleWriteResult result = c->pushEvent(*event, *cal->googleId);
    if (result.error) std::fprintf(stderr, "Failed to push calendar event %s to Google: %s\n", eventId.c_str(), result.error->c_str());
    g_calendarDirty = true;
    post([] { requestRedraw(); });
  });
}

// ---- Events ----

std::optional<std::string> CalendarModel::createEvent(const CalendarEventFormInput& input) {
  auto db = app().db();
  if (!db) return std::string("No data folder is open.");
  std::string err;
  const auto event = core::createEvent(*db, input, &err);
  if (!event) return err.empty() ? std::string("Could not create the event.") : err;
  events_.push_back(*event);
  touch();
  pushIfGoogle(event->id);
  return std::nullopt;
}

std::optional<std::string> CalendarModel::updateEvent(const Id& id, const CalendarEventFormInput& patch) {
  auto db = app().db();
  if (!db) return std::string("No data folder is open.");
  std::string err;
  const auto event = core::updateEvent(*db, id, patch, &err);
  if (!event) return err.empty() ? std::string("Could not save the event.") : err;
  for (CalendarEvent& e : events_)
    if (e.id == id) e = *event;
  touch();
  pushIfGoogle(id);
  return std::nullopt;
}

void CalendarModel::moveEvent(const Id& id, TimeMs startMs, TimeMs endMs) {
  // Optimistic: a drag should track the pointer, not wait on a round trip
  // (which for a Google event includes a network call).
  for (CalendarEvent& e : events_) {
    if (e.id == id) {
      e.startMs = startMs;
      e.endMs = endMs;
    }
  }
  touch();
  auto db = app().db();
  if (!db) return;
  if (const auto event = core::moveEvent(*db, id, startMs, endMs)) {
    for (CalendarEvent& e : events_)
      if (e.id == id) e = *event;
    touch();
  }
  pushIfGoogle(id);
}

void CalendarModel::removeEvent(const Id& id) {
  auto db = app().db();
  const CalendarEvent* found = findEvent(id);
  if (!db || !found) return;
  const CalendarEvent event = *found;
  events_.erase(std::remove_if(events_.begin(), events_.end(), [&](const CalendarEvent& e) { return e.id == id; }),
                events_.end());
  touch();
  net::GoogleCalendarClient* c = client();
  if (!event.googleEventId || !c) {
    core::deleteEvent(*db, id);
    return;
  }
  runWorker([c, db, event] {
    if (c->isConnected()) {
      const auto cal = core::findCalendar(*db, event.calendarId);
      if (cal && cal->googleId && !cal->readOnly) {
        // Deleting locally anyway: the next sync re-pulls it, which surfaces
        // the failure as "it came back" rather than hiding a live event.
        if (auto err = c->deleteRemoteEvent(*cal->googleId, *event.googleEventId))
          std::fprintf(stderr, "Failed to delete Google event %s: %s\n", event.googleEventId->c_str(), err->c_str());
      }
    }
    core::deleteEvent(*db, event.id);
  });
}

// ---- Calendars ----

void CalendarModel::createCalendar(const std::string& name, const std::string& color) {
  auto db = app().db();
  if (!db) return;
  if (auto cal = core::createLocalCalendar(*db, name, color)) {
    calendars_.push_back(*cal);
    touch();
  }
}

void CalendarModel::updateCalendar(const Id& id, const core::CalendarPatch& patch) {
  auto db = app().db();
  if (!db) return;
  const auto cal = core::updateCalendar(*db, id, patch);
  if (!cal) return;
  for (CalendarCollection& c : calendars_)
    if (c.id == id) c = *cal;
  touch();
  // Hidden Google calendars aren't fetched, so switching one on has to pull
  // its events before anything appears.
  if (patch.visible == true && cal->source == CalendarSource::Google && syncedRange_)
    runSync(syncedRange_->startMs, syncedRange_->endMs);
}

void CalendarModel::removeCalendar(const Id& id) {
  auto db = app().db();
  if (!db) return;
  std::string err;
  if (!core::deleteLocalCalendar(*db, id, &err)) {
    if (!err.empty()) error_ = err;
    return;
  }
  calendars_.erase(std::remove_if(calendars_.begin(), calendars_.end(), [&](const auto& c) { return c.id == id; }),
                   calendars_.end());
  events_.erase(std::remove_if(events_.begin(), events_.end(), [&](const auto& e) { return e.calendarId == id; }),
                events_.end());
  touch();
}

// ---- Google connection ----

void CalendarModel::connectGoogle() {
  net::GoogleCalendarClient* c = client();
  if (!c) return;
  error_.reset();
  // The browser handoff can take a while; 'connecting' keeps the button honest.
  if (google_) {
    google_->status = GoogleCalendarStatus::Connecting;
    google_->message.reset();
  }
  const SyncedRange window{windowStartMs_, windowEndMs_};
  runWorker([c, window] {
    GoogleCalendarState state = c->connect();
    // A fresh connection with no events on screen looks broken, so pull straight
    // away rather than waiting for the 5-minute background tick.
    if (state.status == GoogleCalendarStatus::Connected) {
      const SyncedRange w = defaultSyncWindow();
      state = c->sync(w.startMs, w.endMs);
    }
    post([c, state, window] {
      CalendarModel& m = CalendarModel::get();
      if (client() != c) return;
      m.google_ = state;
      if (state.status == GoogleCalendarStatus::Error && state.message) m.error_ = *state.message;
      if (state.status == GoogleCalendarStatus::Connected)
        m.syncedRange_ = window;
      else
        m.syncedRange_.reset();
      g_calendarDirty = true;
      requestRedraw();
    });
  });
}

void CalendarModel::disconnectGoogle(std::function<void()> done) {
  net::GoogleCalendarClient* c = client();
  if (!c) {
    if (done) done();
    return;
  }
  runWorker([c, done] {
    GoogleCalendarState state = c->disconnect();
    post([c, state, done] {
      CalendarModel& m = CalendarModel::get();
      if (client() == c) {
        m.google_ = state;
        m.syncedRange_.reset();
        g_calendarDirty = true;
      }
      if (done) done();
      requestRedraw();
    });
  });
}

void CalendarModel::syncNow() {
  error_.reset();
  const SyncedRange range = syncedRange_ ? *syncedRange_ : SyncedRange{windowStartMs_, windowEndMs_};
  syncedRange_ = range;
  runSync(range.startMs, range.endMs);
}

void CalendarModel::setCredentials(const std::string& clientId, const std::string& clientSecret) {
  net::GoogleCalendarClient* c = client();
  if (!c) return;
  error_.reset();
  runWorker([c, clientId, clientSecret] {
    const std::optional<std::string> err = c->setCredentials(clientId, clientSecret);
    GoogleCalendarState state = c->getState();
    post([c, err, state] {
      CalendarModel& m = CalendarModel::get();
      if (client() != c) return;
      if (err)
        m.error_ = *err;
      else
        m.google_ = state;
      requestRedraw();
    });
  });
}

void CalendarModel::clearCredentials() {
  net::GoogleCalendarClient* c = client();
  if (!c) return;
  runWorker([c] {
    c->clearCredentials();
    GoogleCalendarState state = c->getState();
    post([c, state] {
      CalendarModel& m = CalendarModel::get();
      if (client() != c) return;
      m.google_ = state;
      requestRedraw();
    });
  });
}

}  // namespace shiba::ui::calendar
