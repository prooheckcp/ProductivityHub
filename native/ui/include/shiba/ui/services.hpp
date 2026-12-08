// Long-lived background services the screens talk to. The app module creates
// the engine-side ones (trackers, heartbeat server); the accounts module creates
// the cloud ones (Supabase, sync, Google Calendar, WakaTime). Every pointer may
// be null (not signed in, not configured, still starting): screens must check.
// Calls that hit the network block, so run them on a worker thread
// (std::thread / std::async) and hop back with core::MainQueue::post().
#pragma once

#include <functional>
#include <optional>

#include "shiba/core/logic/app_tracker.hpp"
#include "shiba/core/logic/code_tracker.hpp"

namespace shiba::net {
class HttpClient;
class SupabaseClient;
class AuthSessionManager;
class PushEngine;
class GoogleCalendarClient;
class WakaTimeImportClient;
}  // namespace shiba::net

namespace shiba::ui {

struct Services {
  // ---- Engine (app module) ----
  // The in-progress app / coding session, not yet stored (Stats "live" rows).
  std::function<std::optional<core::LiveAppUsage>()> liveAppUsage;
  std::function<std::optional<core::LiveCodingSession>()> liveCodingSession;
  // Heartbeat server port actually bound (0 when not listening). Settings shows it.
  std::function<int()> heartbeatPort;
  // Settings > Code tracker: window.api.code.getStatus() / code.resetStats() (tracker part).
  std::function<core::CodeTrackerStatus()> codeTrackerStatus;
  std::function<void()> resetCodeTracker;

  // ---- Cloud (accounts module) ----
  net::HttpClient* http = nullptr;
  net::SupabaseClient* supabase = nullptr;
  net::AuthSessionManager* auth = nullptr;
  net::PushEngine* sync = nullptr;
  net::GoogleCalendarClient* google = nullptr;
  net::WakaTimeImportClient* wakatime = nullptr;
};

Services& services();

}  // namespace shiba::ui
