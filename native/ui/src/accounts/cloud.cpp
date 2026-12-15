// Cloud services setup and the UI side of AuthContext.tsx / ProfileContext.tsx.
//
// Startup (initAccounts): HttpClient, SupabaseClient (session in
// <userData>/supabase-session.json), AuthSessionManager, GoogleCalendarClient,
// WakaTimeImportClient; PushEngine only while a session is confirmed. Fills
// ui::services() and wires the user chip and the auth gate.
#include <SDL3/SDL.h>

#include <atomic>
#include <condition_variable>
#include <cstdlib>
#include <deque>
#include <future>
#include <map>
#include <mutex>
#include <random>
#include <thread>

#include "accounts.hpp"
#include "accounts_api.hpp"
#include "kv_stores.hpp"
#include "login_reconcile.hpp"
#include "shiba/core/bundle.hpp"
#include "shiba/core/events.hpp"
#include "shiba/core/logic/catalogs.hpp"
#include "shiba/core/logic/leaderboard.hpp"
#include "shiba/core/main_queue.hpp"
#include "shiba/core/paths.hpp"
#include "shiba/platform/memory.hpp"
#include "shiba/core/stores/achievements.hpp"
#include "shiba/core/stores/app_usage.hpp"
#include "shiba/core/stores/calendar.hpp"
#include "shiba/core/stores/code_sessions.hpp"
#include "shiba/core/stores/settings.hpp"
#include "shiba/core/stores/store_context.hpp"
#include "shiba/core/time_util.hpp"
#include "shiba/net/google_calendar.hpp"
#include "shiba/net/http.hpp"
#include "shiba/net/profile.hpp"
#include "shiba/net/leaderboard.hpp"
#include "shiba/net/supabase.hpp"
#include "shiba/net/sync.hpp"
#include "shiba/net/wakatime.hpp"
#include "shiba/platform/secrets.hpp"
#include "shiba/ui/app_context.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/services.hpp"
#include "shiba_build_config.hpp"

namespace shiba::ui::accounts {
namespace {

std::string envStr(const char* name) {
  const char* v = std::getenv(name);
  return v ? std::string(v) : std::string();
}

// ---- Worker pool -------------------------------------------------------------------

class Workers {
 public:
  void start(int n) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!threads_.empty()) return;
    stopping_ = false;
    for (int i = 0; i < n; ++i) threads_.emplace_back([this] { loop(); });
  }
  void post(std::function<void()> fn) {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      if (stopping_) return;
      if (threads_.empty()) {
        // Not started (no init yet): run on a short-lived thread rather than drop it.
        std::thread(std::move(fn)).detach();
        return;
      }
      queue_.push_back(std::move(fn));
    }
    cv_.notify_one();
  }
  void stop() {
    std::vector<std::thread> threads;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      stopping_ = true;
      queue_.clear();
      threads.swap(threads_);
    }
    cv_.notify_all();
    for (auto& t : threads)
      if (t.joinable()) t.join();
  }

 private:
  void loop() {
    for (;;) {
      std::function<void()> fn;
      {
        std::unique_lock<std::mutex> lock(mutex_);
        cv_.wait(lock, [this] { return stopping_ || !queue_.empty(); });
        if (stopping_) return;
        fn = std::move(queue_.front());
        queue_.pop_front();
      }
      try {
        fn();
      } catch (const std::exception& e) {
        SDL_Log("[accounts] worker task failed: %s", e.what());
      } catch (...) {
        SDL_Log("[accounts] worker task failed");
      }
    }
  }
  std::mutex mutex_;
  std::condition_variable cv_;
  std::deque<std::function<void()>> queue_;
  std::vector<std::thread> threads_;
  bool stopping_ = false;
};

// ---- Module state --------------------------------------------------------------------

struct Cloud {
  bool initialized = false;
  bool configured = false;
  std::shared_ptr<net::HttpClient> http;
  std::shared_ptr<net::KeyValueStore> sessionStore;
  std::shared_ptr<net::SupabaseClient> supabase;
  std::shared_ptr<net::AuthSessionManager> auth;
  std::shared_ptr<net::SecretStore> secrets;
  std::unique_ptr<net::GoogleCalendarClient> google;
  std::unique_ptr<net::WakaTimeImportClient> wakatime;

  std::mutex pushMutex;
  std::shared_ptr<net::PushEngine> push;

  // The upload prompt: the completeLogin worker waits on this.
  std::mutex promptMutex;
  std::shared_ptr<std::promise<bool>> prompt;

  std::vector<core::EventBus::SubscriptionId> subs;
  std::atomic<bool> shuttingDown{false};
};

// Both are deliberately leaked: a static destructor running at exit would
// destroy joinable std::threads (std::terminate, exit code 134) or join a worker
// stuck in a network call. shutdownAccounts() is the orderly stop; without it
// the process exit simply ends the threads.
Cloud& cloud() {
  static Cloud* c = new Cloud;
  return *c;
}

Workers& workers() {
  static Workers* w = new Workers;
  return *w;
}

AuthView g_auth;
ProfileView g_profile;
std::string g_profileUser;        // the user g_profile belongs to
uint64_t g_profileGeneration = 0;  // drops stale loads after a sign-out / switch
bool g_profileInitTried = false;
bool g_countryTried = false;

core::StoreContext* stores() { return app().stores; }

template <class F>
void onMain(F&& fn) {
  core::MainQueue::instance().post(std::forward<F>(fn));
}

nlohmann::json bundleJson(const DataBundle& b) { return nlohmann::json::parse(core::bundleToJson(b).dump()); }

// ---- UI copies -----------------------------------------------------------------------

void refreshUserChip() {
  UserChipInfo& u = app().user;
  // UserChip.tsx: an account whose session hasn't been confirmed yet must not be
  // presented as a guest.
  const bool pending = isPending();
  const bool guest = !isSignedIn();
  u.isGuest = guest;
  if (pending) {
    u.name = "Account";
    u.subtitle = "Reconnecting…";
    u.avatar = nullptr;
  } else if (guest) {
    u.name = "Guest";
    u.subtitle = "Local only";
    u.avatar = nullptr;
  } else {
    const auto& p = g_profile.profile;
    const std::string email = g_auth.user->email.value_or("");
    u.name = p && p->username && !p->username->empty() ? *p->username : (!email.empty() ? email : "Account");
    u.subtitle = email;
    u.avatar = p ? avatarTexture(p->avatarUrl) : nullptr;
  }
  requestRedraw();
}

void loadProfile();
void updatePushEngine();
void profileEffects();

void applySnapshot(const net::AuthSnapshot& s) {
  const std::string before = g_auth.user ? g_auth.user->id : std::string();
  g_auth.status = s.status;
  g_auth.user = s.user;
  g_auth.reconnecting = s.reconnecting;
  g_auth.signInOpen = s.signInOpen;
  g_auth.authError = s.authError;
  const std::string after = g_auth.user ? g_auth.user->id : std::string();
  if (before != after) loadProfile();
  refreshUserChip();
  workers().post(updatePushEngine);
}

// ---- Login reconcile hooks -------------------------------------------------------

bool askUploadBlocking() {
  auto promise = std::make_shared<std::promise<bool>>();
  auto future = promise->get_future();
  {
    std::lock_guard<std::mutex> lock(cloud().promptMutex);
    if (cloud().shuttingDown) return false;
    cloud().prompt = promise;
  }
  onMain([] {
    g_auth.uploadPromptOpen = true;
    requestRedraw();
  });
  return future.get();
}

void completeLoginHook(const net::AuthUser& user) {
  core::StoreContext* ctx = stores();
  Cloud& c = cloud();
  if (!ctx || !c.supabase) return;
  AccountLoginHooks hooks;
  hooks.getAuthState = [ctx] { return ctx->getAuthState(); };
  hooks.getActiveBundle = [ctx] {
    auto db = ctx->db();
    return db ? core::buildBundle(*db) : DataBundle{};
  };
  hooks.setAccountIdentity = [ctx](const std::string& id) {
    std::string err;
    if (!ctx->setIdentity(AuthMode::Account, id, true, &err)) SDL_Log("[accounts] setIdentity failed: %s", err.c_str());
  };
  hooks.restoreRemote = [ctx](const nlohmann::json& remote) {
    auto db = ctx->db();
    if (!db) return false;
    std::string err;
    const bool ok = core::restoreSyncedBundle(*db, ctx->identityRoot(), core::partialBundleFromJson(remote), &err);
    if (!ok) SDL_Log("[accounts] restoring the cloud copy failed: %s", err.c_str());
    return ok;
  };
  hooks.adoptGuestData = [ctx](const std::string& id, const DataBundle& guest) {
    std::string err;
    const bool ok = ctx->adoptGuestData(id, guest, &err);
    if (!ok) SDL_Log("[accounts] adopting guest data failed: %s", err.c_str());
    return ok;
  };
  hooks.askUpload = askUploadBlocking;
  hooks.toJson = bundleJson;
  auto kv = syncStateStoreFor(core::accountRoot(ctx->userDataDir(), user.id));
  const AccountLoginResult r = reconcileLogin(*c.supabase, *kv, user.id, hooks);
  if (r.pullFailed) SDL_Log("[accounts] cloud pull failed at login; uploads held until a pull succeeds");
  // notifyDataReloaded(): providers that don't remount re-read after the switch.
  onMain([] { reloadSettingsFromStore(); });
}

// ---- Push engine -----------------------------------------------------------------

struct PendingGate {
  std::mutex mutex;
  int64_t lastTry = 0;
};

// True when uploads for `userId` must be held back (a login pull failed and no
// pull has succeeded since). Retries the pull at most once a minute.
bool uploadsHeld(const std::string& userId, net::KeyValueStore& kv, PendingGate& gate) {
  if (!isPullPending(kv, userId)) return false;
  core::StoreContext* ctx = stores();
  Cloud& c = cloud();
  if (!ctx || !c.supabase) return true;
  {
    std::lock_guard<std::mutex> lock(gate.mutex);
    const int64_t now = core::nowMs();
    if (now - gate.lastTry < net::kSyncTickMs) return true;
    gate.lastTry = now;
  }
  const PendingPull r = resolvePendingPull(*c.supabase, kv, userId, [ctx, userId](const nlohmann::json& remote) {
    const AuthState st = ctx->getAuthState();
    if (st.mode != AuthMode::Account || st.userId.value_or("") != userId) return false;
    auto db = ctx->db();
    if (!db) return false;
    return core::restoreSyncedBundle(*db, ctx->identityRoot(), core::partialBundleFromJson(remote));
  });
  if (r == PendingPull::Resolved) {
    onMain([] { reloadSettingsFromStore(); });
    return false;
  }
  return r != PendingPull::NotPending;
}

std::shared_ptr<net::PushEngine> makePushEngine(const std::string& userId) {
  core::StoreContext* ctx = stores();
  Cloud& c = cloud();
  auto kv = syncStateStoreFor(core::accountRoot(ctx->userDataDir(), userId));
  auto gate = std::make_shared<PendingGate>();
  auto cached = std::make_shared<std::optional<nlohmann::json>>();
  net::SyncDataSource src;
  src.authState = [ctx] { return ctx->getAuthState(); };
  src.codingLeaderboardRows = [ctx, userId, kv, gate] {
    std::vector<net::CodingLeaderboardRow> out;
    if (uploadsHeld(userId, *kv, *gate)) return out;
    auto db = ctx->db();
    if (!db) return out;
    for (const auto& r : core::buildCodingLeaderboardRows(userId, core::listCodingSessions(*db), core::nowMs()))
      out.push_back({r.language, r.allTimeMs, r.todayMs, r.todayDate, r.weekMs, r.weekKey});
    return out;
  };
  src.appLeaderboardRows = [ctx, userId, kv, gate] {
    std::vector<net::AppLeaderboardRow> out;
    if (isPullPending(*kv, userId)) return out;
    auto db = ctx->db();
    if (!db) return out;
    for (const auto& r : core::buildAppLeaderboardRows(userId, core::listAppUsageSessions(*db), core::nowMs()))
      out.push_back({r.category, r.item, r.allTimeMs, r.todayMs, r.todayDate, r.weekMs, r.weekKey});
    platform::releaseFreeMemory();  // the full session list was just freed; hand the pages back
    return out;
  };
  // An empty signature equals the engine's initial "last uploaded" value, so a
  // held account never uploads its snapshot.
  src.signature = [ctx, userId, kv, gate, cached]() -> std::string {
    cached->reset();
    if (uploadsHeld(userId, *kv, *gate)) return "";
    auto db = ctx->db();
    if (!db) return "";
    *cached = bundleJson(core::buildBundle(*db));
    return net::bundleSignature(**cached);
  };
  src.bundle = [ctx, cached]() -> nlohmann::json {
    if (*cached) {
      nlohmann::json j = std::move(**cached);
      cached->reset();
      return j;
    }
    auto db = ctx->db();
    return db ? bundleJson(core::buildBundle(*db)) : nlohmann::json::object();
  };
  // The bundle is the user's whole history as JSON: don't keep it (or its freed
  // pages) until the next backup.
  src.backupFinished = [cached] {
    cached->reset();
    platform::releaseFreeMemory();
  };
  return std::make_shared<net::PushEngine>(c.supabase, userId, std::move(src), kv);
}

// Worker thread. Runs the engine only for a confirmed session whose identity is
// the active folder (TS: status === 'authenticated' && user).
void updatePushEngine() {
  Cloud& c = cloud();
  core::StoreContext* ctx = stores();
  if (!c.auth || !ctx || c.shuttingDown) return;
  const net::AuthSnapshot s = c.auth->snapshot();
  const AuthState st = ctx->getAuthState();
  std::string desired;
  if (s.status == net::AuthStatus::Authenticated && s.user && st.mode == AuthMode::Account && st.userId == s.user->id)
    desired = s.user->id;
  std::lock_guard<std::mutex> lock(c.pushMutex);
  if (c.push && c.push->userId() != desired) {
    auto old = std::move(c.push);
    services().sync = nullptr;
    old->stop();
  }
  if (!c.push && !desired.empty() && !c.shuttingDown) {
    c.push = makePushEngine(desired);
    c.push->start();
    auto raw = c.push.get();
    onMain([raw] { services().sync = raw; });
  }
}

// ---- Profile (ProfileContext.tsx) ---------------------------------------------------

void loadProfile() {
  const uint64_t gen = ++g_profileGeneration;
  g_profileInitTried = false;
  g_countryTried = false;
  if (!g_auth.user) {
    g_profile = {};
    g_profileUser.clear();
    return;
  }
  const std::string userId = g_auth.user->id;
  g_profileUser = userId;
  g_profile.loading = true;
  Cloud& c = cloud();
  if (!c.supabase || screenshotMode()) return;
  auto client = c.supabase;
  workers().post([client, userId, gen] {
    shiba::Profile p = net::fetchProfile(*client, userId);
    onMain([p, gen] {
      if (gen != g_profileGeneration) return;
      g_profile.profile = p;
      g_profile.loading = false;
      refreshUserChip();
      profileEffects();
    });
  });
}

void setProfileField(const std::function<void(shiba::Profile&)>& fn) {
  if (g_profile.profile) fn(*g_profile.profile);
  refreshUserChip();
}

// /^shiba_[0-9a-f]{8}$/i: a username the DB trigger auto-assigned.
bool isDefaultUsername(const std::string& s) {
  if (s.size() != 14) return false;
  for (size_t i = 0; i < 6; ++i)
    if (std::tolower(static_cast<unsigned char>(s[i])) != "shiba_"[i]) return false;
  for (size_t i = 6; i < s.size(); ++i)
    if (!std::isxdigit(static_cast<unsigned char>(s[i]))) return false;
  return true;
}

std::optional<std::string> detectCountryCode() {
  int count = 0;
  SDL_Locale** locales = SDL_GetPreferredLocales(&count);
  std::optional<std::string> out;
  if (locales && count > 0 && locales[0]) {
    std::string tag = locales[0]->language ? locales[0]->language : "";
    if (locales[0]->country) tag += std::string("-") + locales[0]->country;
    out = core::countryFromLocaleTag(tag);
  }
  if (locales) SDL_free(locales);
  return out;
}

// The two first-login effects: random username + template avatar, and the
// country auto-detect. Both skip accounts still in onboarding.
void profileEffects() {
  if (!g_auth.user || !g_profile.profile || !g_profile.profile->onboardedAt) return;
  Cloud& c = cloud();
  core::StoreContext* ctx = stores();
  if (!c.supabase || !ctx || screenshotMode()) return;
  const std::string userId = g_auth.user->id;
  const shiba::Profile p = *g_profile.profile;
  auto client = c.supabase;
  auto http = c.http;
  const uint64_t gen = g_profileGeneration;

  auto kv = syncStateStoreFor(core::accountRoot(ctx->userDataDir(), userId));
  const std::string flagKey = "profile-initialized-" + userId;
  if (!g_profileInitTried && !kv->getItem(flagKey)) {
    g_profileInitTried = true;
    workers().post([client, kv, flagKey, userId, p, gen] {
      bool touched = false;
      std::optional<std::string> newName, newAvatar;
      if (!p.username || p.username->empty() || isDefaultUsername(*p.username)) {
        for (int attempt = 0; attempt < 5; ++attempt) {
          const std::string name = core::randomUsername();
          if (!net::updateUsername(*client, userId, name, core::nowMs()).error) {
            touched = true;
            newName = name;
            break;
          }
        }
      } else {
        touched = true;
      }
      if (!p.avatarUrl) {
        static std::mt19937 rng{std::random_device{}()};
        const std::string token = templateToken(static_cast<int>(rng() % 6));
        if (!net::setAvatarValue(*client, userId, token, core::nowMs()).error) {
          touched = true;
          newAvatar = token;
        }
      }
      if (touched) kv->setItem(flagKey, "1");
      onMain([gen, newName, newAvatar, touched] {
        if (gen != g_profileGeneration) return;
        if (!touched) g_profileInitTried = false;  // retry next load
        setProfileField([&](shiba::Profile& pr) {
          if (newName) pr.username = newName;
          if (newAvatar) pr.avatarUrl = newAvatar;
        });
      });
    });
  }
  if (!p.country && !g_countryTried) {
    g_countryTried = true;
    workers().post([client, http, userId, gen] {
      // resolveCountry(): IP first, then the OS locale region.
      std::optional<std::string> country = net::fetchCountryByIp(*http);
      if (!country) country = detectCountryCode();
      bool ok = false;
      if (country) ok = !net::updateCountry(*client, userId, country, core::nowMs()).error;
      onMain([gen, country, ok] {
        if (gen != g_profileGeneration) return;
        if (!ok) {
          g_countryTried = false;
          return;
        }
        setProfileField([&](shiba::Profile& pr) { pr.country = country; });
      });
    });
  }
}

// ---- Avatar downloads ------------------------------------------------------------

struct AvatarCache {
  std::map<std::string, std::shared_ptr<Texture>> textures;
  std::map<std::string, bool> inFlight;
};
AvatarCache& avatarCache() {
  static AvatarCache c;
  return c;
}

// ---- Google Calendar store callbacks (core calendar store) ----------------------

net::GoogleCalendarStore makeGoogleStore() {
  net::GoogleCalendarStore s;
  auto db = [] { return app().db(); };
  s.listCalendars = [db] {
    auto d = db();
    return d ? core::listCalendars(*d) : std::vector<CalendarCollection>{};
  };
  s.listPendingSyncEvents = [db] {
    auto d = db();
    return d ? core::listPendingSyncEvents(*d) : std::vector<CalendarEvent>{};
  };
  s.markEventSynced = [db](const std::string& id, const std::string& gid, std::optional<int64_t> at) {
    if (auto d = db()) core::markEventSynced(*d, id, gid, at);
  };
  s.replaceGoogleCalendars = [db](const std::vector<net::GoogleCalendarInput>& in) {
    auto d = db();
    if (!d) return std::vector<CalendarCollection>{};
    std::vector<core::RemoteGoogleCalendar> remote;
    for (const auto& c : in) remote.push_back({c.googleId, c.name, c.color, c.readOnly, c.primary});
    return core::replaceGoogleCalendars(*d, remote);
  };
  s.applyGoogleSync = [db](const std::string& calendarId, const std::vector<net::GoogleEventInstance>& in, int64_t ws,
                           int64_t we) {
    auto d = db();
    if (!d) return;
    std::vector<core::GoogleEventInstance> out;
    out.reserve(in.size());
    for (const auto& e : in)
      out.push_back({e.googleEventId, e.recurringEventId, e.title, e.description, e.location, e.allDay, e.startMs, e.endMs,
                     e.reminderMinutes, e.googleUpdatedAt, e.color, e.cancelled});
    core::applyGoogleSync(*d, calendarId, out, ws, we);
  };
  s.getStoredGoogleState = [db] {
    auto d = db();
    net::GoogleStoredState out;
    if (!d) return out;
    const auto st = core::getStoredGoogleState(*d);
    out.account = st.account;
    out.lastSyncedAt = st.lastSyncedAt;
    return out;
  };
  s.setStoredGoogleState = [db](const net::GoogleStatePatch& p) {
    auto d = db();
    if (!d) return;
    core::StoredGoogleStatePatch patch;
    if (p.setAccount) patch.account = p.account;
    if (p.setLastSyncedAt) patch.lastSyncedAt = p.lastSyncedAt;
    core::setStoredGoogleState(*d, patch);
  };
  s.clearGoogleCalendarData = [db] {
    if (auto d = db()) core::clearGoogleCalendarData(*d);
  };
  return s;
}

std::string localTimeZoneName() {
  // IANA name from $TZ or /etc/localtime (macOS / Linux); "" lets the client omit it.
  if (const char* tz = std::getenv("TZ"); tz && *tz) return tz[0] == ':' ? tz + 1 : tz;
  std::error_code ec;
  const auto target = std::filesystem::read_symlink("/etc/localtime", ec);
  if (ec) return "";
  const std::string s = target.string();
  const auto pos = s.find("zoneinfo/");
  return pos == std::string::npos ? "" : s.substr(pos + 9);
}

// ---- Debug states (screenshot checks) --------------------------------------------

void applyDebugState() {
  const std::string& d = debugState();
  if (d.empty()) return;
  auto mockUser = [] {
    net::AuthUser u;
    u.id = "00000000-0000-4000-8000-000000000001";
    u.email = "shiba@example.com";
    return u;
  };
  if (debugStateIs("auth.loading")) {
    g_auth.status = net::AuthStatus::Loading;
  } else if (debugStateIs("auth.login")) {
    g_auth.status = net::AuthStatus::NeedsAuth;
    g_auth.user.reset();
    g_auth.signInOpen = d == "auth.login.inapp";
    if (d == "auth.login.error") g_auth.authError = "Invalid login credentials";
    if (d == "auth.login.disabled") g_auth.supabaseEnabled = false;
  } else if (debugStateIs("auth.upload-prompt")) {
    g_auth.status = net::AuthStatus::NeedsAuth;
    g_auth.uploadPromptOpen = true;
  } else if (debugStateIs("auth.onboarding")) {
    g_auth.status = net::AuthStatus::Authenticated;
    g_auth.user = mockUser();
    g_profile.profile = shiba::Profile{g_auth.user->id, std::nullopt, std::nullopt, std::nullopt, std::nullopt};
  } else if (debugStateIs("account.signed-in") || debugStateIs("leaderboard") || debugStateIs("wakatime")) {
    g_auth.status = net::AuthStatus::Authenticated;
    g_auth.user = mockUser();
    g_auth.supabaseEnabled = true;
    g_profile.profile =
        shiba::Profile{g_auth.user->id, std::string("SwiftShiba4821"), templateToken(2), std::string("JP"), std::string("2026-12-01T00:00:00Z")};
  } else if (debugStateIs("account.guest")) {
    g_auth.status = net::AuthStatus::Guest;
    g_auth.user.reset();
  } else if (debugStateIs("account.pending")) {
    g_auth.status = net::AuthStatus::Authenticated;
    g_auth.user.reset();
  }
}

}  // namespace

// ==== Public (module) API ============================================================

bool screenshotMode() {
  static const bool v = !envStr("SHIBA_SCREENSHOT").empty();
  return v;
}

const std::string& debugState() {
  static const std::string v = envStr("SHIBA_DEBUG_STATE");
  return v;
}

bool debugStateIs(const char* prefix) {
  const std::string& d = debugState();
  const std::string p(prefix);
  return d == p || (d.size() > p.size() && d.compare(0, p.size(), p) == 0 && d[p.size()] == '.');
}

const AuthView& auth() { return g_auth; }
const ProfileView& profile() { return g_profile; }
net::SupabaseClient* supabase() { return cloud().supabase.get(); }

std::shared_ptr<net::AppIconShare> appIconShare() {
  static std::mutex m;
  static std::shared_ptr<net::AppIconShare> share;
  std::lock_guard<std::mutex> lock(m);
  if (!share && cloud().supabase && !screenshotMode()) share = std::make_shared<net::AppIconShare>(cloud().supabase);
  return share;
}

void runAsync(std::function<void()> fn) { workers().post(std::move(fn)); }

bool openUrl(const std::string& url) { return SDL_OpenURL(url.c_str()); }

void reloadSettingsFromStore() {
  auto db = app().db();
  if (!db) return;
  app().loadSettings(core::getSettings(*db));
  const auto progress = core::getAchievementProgress(*db);
  std::set<std::string> ids;
  for (const auto& [id, at] : progress.unlocked) ids.insert(id);
  app().setUnlockedAchievements(std::move(ids));
  requestRedraw();
}

void signInWithPassword(const std::string& email, const std::string& password,
                        std::function<void(const net::SignResult&)> done) {
  auto a = cloud().auth;
  if (!a) {
    done({std::string("Account sync isn’t configured in this build.")});
    return;
  }
  workers().post([a, email, password, done] {
    net::SignResult r = a->signInWithPassword(email, password);
    onMain([r, done] { done(r); });
  });
}

void signUp(const std::string& email, const std::string& password, std::function<void(const net::SignResult&)> done) {
  auto a = cloud().auth;
  if (!a) {
    done({std::string("Account sync isn’t configured in this build.")});
    return;
  }
  workers().post([a, email, password, done] {
    net::SignResult r = a->signUp(email, password);
    onMain([r, done] { done(r); });
  });
}

void signInWithOAuth(const std::string& provider, std::function<void(const net::SignResult&)> done) {
  auto a = cloud().auth;
  if (!a) {
    done({std::string("Account sync isn’t configured in this build.")});
    return;
  }
  workers().post([a, provider, done] {
    // Opening the browser happens on the UI thread (SDL_OpenURL).
    net::SignResult r = a->signInWithOAuth(provider, [](const std::string& url) {
      onMain([url] { SDL_OpenURL(url.c_str()); });
      return true;
    });
    onMain([r, done] { done(r); });
  });
}

void continueAsGuest() {
  if (auto a = cloud().auth) {
    workers().post([a] { a->continueAsGuest(); });
  } else if (core::StoreContext* ctx = stores()) {
    ctx->setIdentity(AuthMode::Guest, std::nullopt, true);
    g_auth.status = net::AuthStatus::Guest;
    g_auth.signInOpen = false;
    reloadSettingsFromStore();
    refreshUserChip();
  }
}

void openSignIn() {
  if (auto a = cloud().auth) {
    a->openSignIn();  // no network; onChange posts the new state
  } else {
    g_auth.authError.reset();
    g_auth.signInOpen = true;
    g_auth.status = net::AuthStatus::NeedsAuth;
  }
  requestRedraw();
}

void closeSignIn() {
  if (auto a = cloud().auth) {
    a->closeSignIn();
  } else {
    core::StoreContext* ctx = stores();
    const bool account = ctx && ctx->getAuthState().mode == AuthMode::Account;
    g_auth.signInOpen = false;
    g_auth.status = account ? net::AuthStatus::Authenticated : net::AuthStatus::Guest;
    refreshUserChip();
  }
  requestRedraw();
}

void signOut() {
  if (auto a = cloud().auth) {
    // supabase.auth.signOut() needs the network: worker thread.
    workers().post([a] {
      a->signOut();
      onMain([] { reloadSettingsFromStore(); });
    });
  }
}

void resolveUploadPrompt(bool upload) {
  g_auth.uploadPromptOpen = false;
  std::shared_ptr<std::promise<bool>> p;
  {
    std::lock_guard<std::mutex> lock(cloud().promptMutex);
    p = std::move(cloud().prompt);
  }
  if (p) p->set_value(upload);
  requestRedraw();
}

// ---- Profile actions ----

namespace {
template <class Work>
void profileWrite(ErrorCallback done, Work work, std::function<void()> onOk) {
  Cloud& c = cloud();
  if (!g_auth.user || !c.supabase) {
    done(std::string("Not signed in."));
    return;
  }
  auto client = c.supabase;
  const std::string userId = g_auth.user->id;
  const uint64_t gen = g_profileGeneration;
  workers().post([client, userId, work, done, onOk, gen] {
    std::optional<std::string> err = work(*client, userId);
    onMain([err, done, onOk, gen] {
      if (!err && gen == g_profileGeneration && onOk) onOk();
      done(err);
    });
  });
}
}  // namespace

void updateUsername(const std::string& username, ErrorCallback done) {
  std::string trimmed = username;
  trimmed.erase(0, trimmed.find_first_not_of(" \t\n\r"));
  trimmed.erase(trimmed.find_last_not_of(" \t\n\r") + 1);
  if (g_auth.user && trimmed.empty()) {
    done(std::string("Username cannot be empty."));
    return;
  }
  profileWrite(
      done,
      [trimmed](net::SupabaseClient& c, const std::string& id) -> std::optional<std::string> {
        auto r = net::updateUsername(c, id, trimmed, core::nowMs());
        if (r.error && r.errorCode == "23505") return std::string("That username is already taken.");
        return r.error;
      },
      [trimmed] { setProfileField([&](shiba::Profile& p) { p.username = trimmed; }); });
}

void updateCountry(const std::optional<std::string>& country, ErrorCallback done) {
  profileWrite(
      done,
      [country](net::SupabaseClient& c, const std::string& id) { return net::updateCountry(c, id, country, core::nowMs()).error; },
      [country] { setProfileField([&](shiba::Profile& p) { p.country = country; }); });
}

void chooseAvatarTemplate(int index, ErrorCallback done) {
  const std::string token = templateToken(index);
  profileWrite(
      done,
      [token](net::SupabaseClient& c, const std::string& id) { return net::setAvatarValue(c, id, token, core::nowMs()).error; },
      [token] { setProfileField([&](shiba::Profile& p) { p.avatarUrl = token; }); });
}

void uploadAvatar(std::string bytes, std::string contentType,
                  std::function<void(const std::optional<std::string>&, const std::optional<std::string>&)> done) {
  Cloud& c = cloud();
  if (!g_auth.user || !c.supabase) {
    done(std::string("Not signed in."), std::nullopt);
    return;
  }
  auto client = c.supabase;
  const std::string userId = g_auth.user->id;
  const uint64_t gen = g_profileGeneration;
  workers().post([client, userId, bytes = std::move(bytes), contentType = std::move(contentType), done, gen] {
    net::AvatarUploadResult r = net::uploadAvatar(*client, userId, bytes, contentType, core::nowMs());
    onMain([r, done, gen] {
      if (!r.error && r.url && gen == g_profileGeneration) setProfileField([&](shiba::Profile& p) { p.avatarUrl = r.url; });
      done(r.error, r.error ? std::nullopt : r.url);
    });
  });
}

void completeOnboarding(const std::string& username, const std::optional<std::string>& avatarUrl,
                        const std::optional<std::string>& country, ErrorCallback done) {
  std::string trimmed = username;
  trimmed.erase(0, trimmed.find_first_not_of(" \t\n\r"));
  trimmed.erase(trimmed.find_last_not_of(" \t\n\r") + 1);
  if (g_auth.user && trimmed.empty()) {
    done(std::string("empty"));
    return;
  }
  profileWrite(
      done,
      [trimmed, avatarUrl, country](net::SupabaseClient& c, const std::string& id) -> std::optional<std::string> {
        auto r = net::completeOnboarding(c, id, trimmed, avatarUrl, country, core::nowMs());
        // 23505 = unique_violation: taken between the check and this write.
        if (r.error) return r.errorCode == "23505" ? std::string("taken") : r.error;
        return std::nullopt;
      },
      [trimmed, avatarUrl, country] {
        setProfileField([&](shiba::Profile& p) {
          p.username = trimmed;
          p.avatarUrl = avatarUrl;
          p.country = country;
          p.onboardedAt = core::toIsoString(core::nowMs());
        });
      });
}

// ---- Avatars ----

std::string templateToken(int index) { return "template:" + std::to_string(index); }

std::optional<int> templateIndex(const std::optional<std::string>& value) {
  if (!value || value->rfind("template:", 0) != 0) return std::nullopt;
  try {
    return std::stoi(value->substr(9));
  } catch (...) {
    return std::nullopt;
  }
}

std::shared_ptr<Texture> avatarTexture(const std::optional<std::string>& avatarUrl) {
  if (!avatarUrl || avatarUrl->empty()) return nullptr;
  if (auto idx = templateIndex(avatarUrl)) return avatarTemplate(*idx >= 0 && *idx < 6 ? *idx : 0);
  AvatarCache& cache = avatarCache();
  const std::string url = *avatarUrl;
  auto it = cache.textures.find(url);
  if (it != cache.textures.end()) return it->second;
  if (cache.inFlight[url] || screenshotMode()) return nullptr;
  auto http = cloud().http;
  if (!http) return nullptr;
  cache.inFlight[url] = true;
  workers().post([http, url] {
    net::HttpResponse res = http->send(net::HttpRequest(net::HttpMethod::Get, url));
    std::string body = res.ok() ? std::move(res.body) : std::string();
    onMain([url, body = std::move(body)] {
      AvatarCache& c = avatarCache();
      c.inFlight[url] = false;
      std::shared_ptr<Texture> tex;
      if (!body.empty()) tex = Texture::fromMemory(reinterpret_cast<const unsigned char*>(body.data()), body.size());
      c.textures[url] = tex;  // null too: a broken URL is not retried every frame
      refreshUserChip();
    });
  });
  return nullptr;
}

std::string initials(const std::string& name) {
  // parts.length > 1 ? parts[0][0] + parts[1][0] : name.slice(0, 2), upper-cased.
  std::vector<std::string> parts;
  std::string cur;
  for (char ch : name) {
    if (ch == ' ' || ch == '\t' || ch == '\n') {
      if (!cur.empty()) parts.push_back(cur), cur.clear();
    } else {
      cur += ch;
    }
  }
  if (!cur.empty()) parts.push_back(cur);
  auto firstChar = [](const std::string& s) {
    if (s.empty()) return std::string();
    const unsigned char c = static_cast<unsigned char>(s[0]);
    const size_t len = c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : 4;
    return s.substr(0, len);
  };
  std::string out;
  if (parts.size() > 1) {
    out = firstChar(parts[0]) + firstChar(parts[1]);
  } else {
    std::string s = name;
    out = firstChar(s);
    out += firstChar(s.substr(out.size()));
  }
  for (char& ch : out)
    if (static_cast<unsigned char>(ch) < 0x80) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
  return out;
}

// ---- File dialogs ----

namespace {
struct DialogCall {
  std::vector<SDL_DialogFileFilter> filters;
  std::vector<FileFilter> keep;
  std::function<void(std::optional<std::string>)> done;
};
void SDLCALL dialogCallback(void* userdata, const char* const* filelist, int) {
  auto* call = static_cast<DialogCall*>(userdata);
  std::optional<std::string> path;
  if (filelist && filelist[0]) path = std::string(filelist[0]);
  auto done = std::move(call->done);
  delete call;
  onMain([done, path] { done(path); });
}
DialogCall* makeCall(std::vector<FileFilter> filters, std::function<void(std::optional<std::string>)> done) {
  auto* call = new DialogCall;
  call->keep = std::move(filters);
  for (const auto& f : call->keep) call->filters.push_back({f.name, f.pattern});
  call->done = std::move(done);
  return call;
}
}  // namespace

void showOpenFileDialog(std::vector<FileFilter> filters, std::function<void(std::optional<std::string>)> done) {
  DialogCall* call = makeCall(std::move(filters), std::move(done));
  SDL_ShowOpenFileDialog(dialogCallback, call, SDL_GetKeyboardFocus(), call->filters.data(),
                         static_cast<int>(call->filters.size()), nullptr, false);
}

void showSaveFileDialog(std::vector<FileFilter> filters, const std::string& defaultName,
                        std::function<void(std::optional<std::string>)> done) {
  DialogCall* call = makeCall(std::move(filters), std::move(done));
  std::string location;
  if (const char* home = SDL_GetUserFolder(SDL_FOLDER_DOWNLOADS)) location = std::string(home) + defaultName;
  else location = defaultName;
  SDL_ShowSaveFileDialog(dialogCallback, call, SDL_GetKeyboardFocus(), call->filters.data(),
                         static_cast<int>(call->filters.size()), location.c_str());
}

}  // namespace shiba::ui::accounts

// ==== App-facing API ====================================================================

namespace shiba::ui {

using namespace accounts;

void initAccounts() {
  Cloud& c = cloud();
  if (c.initialized) return;
  c.initialized = true;
  workers().start(2);
  core::StoreContext* ctx = app().stores;

  const net::SupabaseConfig config{buildconfig::kRENDERER_VITE_SUPABASE_URL, buildconfig::kRENDERER_VITE_SUPABASE_ANON_KEY, ""};
  c.configured = config.configured() && ctx != nullptr;
  g_auth.supabaseEnabled = config.configured();

  c.http = std::make_shared<net::HttpClient>(4);
  services().http = c.http.get();

  if (ctx) {
    // Development runs (SHIBA_USER_DATA_DIR) get their own Keychain service so a
    // scratch copy of the data never touches the real app's secrets.
    const std::string service = envStr("SHIBA_USER_DATA_DIR").empty() ? std::string(platform::kSecretService)
                                                                        : std::string(platform::kSecretService) + ".dev";
    c.secrets = std::make_shared<ScopedSecretStore>(service, [ctx] {
      const AuthState st = ctx->getAuthState();
      return st.mode == AuthMode::Account && st.userId ? *st.userId : std::string("guest");
    });
    c.sessionStore = std::make_shared<PrivateFileKeyValueStore>(ctx->userDataDir() / "supabase-session.json");
  } else {
    c.secrets = std::make_shared<net::MemoryKeyValueStore>();
    c.sessionStore = std::make_shared<net::MemoryKeyValueStore>();
  }

  c.supabase = std::make_shared<net::SupabaseClient>(config, c.http, c.sessionStore);
  if (c.configured) services().supabase = c.supabase.get();

  // Google Calendar works without Supabase (its own OAuth client).
  net::GoogleCalendarOptions gopts;
  gopts.openUrl = [](const std::string& url) {
    onMain([url] { SDL_OpenURL(url.c_str()); });
    return true;
  };
  gopts.timeZone = localTimeZoneName;
  if (*buildconfig::kMAIN_VITE_GOOGLE_CLIENT_ID) {
    net::GoogleCredentials creds{buildconfig::kMAIN_VITE_GOOGLE_CLIENT_ID, std::nullopt};
    if (*buildconfig::kMAIN_VITE_GOOGLE_CLIENT_SECRET) creds.clientSecret = buildconfig::kMAIN_VITE_GOOGLE_CLIENT_SECRET;
    gopts.buildCredentials = creds;
  }
  c.google = std::make_unique<net::GoogleCalendarClient>(c.http, c.secrets, makeGoogleStore(), gopts);
  services().google = c.google.get();

  if (c.configured) {
    c.wakatime = std::make_unique<net::WakaTimeImportClient>(c.supabase, c.secrets);
    services().wakatime = c.wakatime.get();
  }

  // ---- Auth state machine ----
  if (c.configured) {
    net::AuthHooks hooks;
    hooks.getAuthState = [ctx] { return ctx->getAuthState(); };
    hooks.completeLogin = completeLoginHook;
    hooks.setGuestIdentity = [ctx](bool skipLogin) { ctx->setIdentity(AuthMode::Guest, std::nullopt, skipLogin); };
    hooks.onChange = [](const net::AuthSnapshot& s) {
      if (cloud().shuttingDown) return;
      onMain([s] { applySnapshot(s); });
    };
    c.auth = std::make_shared<net::AuthSessionManager>(c.supabase, hooks);
    services().auth = c.auth.get();
  }

  // Initial state without waiting for the network (AuthContext's first pass).
  if (ctx) {
    const AuthState st = ctx->getAuthState();
    if (st.mode == AuthMode::Account && st.userId) g_auth.status = net::AuthStatus::Authenticated;  // pending
    else if (!c.configured) g_auth.status = net::AuthStatus::Guest;  // cloud disabled: guest is the only mode
    else if (screenshotMode()) g_auth.status = st.skipLogin ? net::AuthStatus::Guest : net::AuthStatus::NeedsAuth;
  } else {
    g_auth.status = net::AuthStatus::Guest;
  }

  // Screenshot runs never touch the network: no background resolve.
  if (c.auth && !screenshotMode()) c.auth->start();

  auto& bus = core::EventBus::instance();
  c.subs.push_back(bus.subscribe(core::topics::kAuthDeepLink, [](const nlohmann::json& payload) {
    if (!payload.is_string()) return;
    auto a = cloud().auth;
    if (!a) return;
    const std::string url = payload.get<std::string>();
    workers().post([a, url] { a->handleDeepLink(url); });
  }));
  c.subs.push_back(bus.subscribe(core::topics::kIdentityChanged, [](const nlohmann::json&) {
    workers().post(updatePushEngine);
    onMain([] { refreshUserChip(); });
  }));

  // UserChip hooks.
  app().onSignIn = [] { openSignIn(); };
  app().onSignOut = [] { signOut(); };

  applyDebugState();
  refreshUserChip();
}

void accountsOnWindowHidden() {
  Cloud& c = cloud();
  std::shared_ptr<net::PushEngine> push;
  {
    std::lock_guard<std::mutex> lock(c.pushMutex);
    push = c.push;
  }
  if (push) push->onWindowHidden();
}

void accountsOnQuit() {
  Cloud& c = cloud();
  std::shared_ptr<net::PushEngine> push;
  {
    std::lock_guard<std::mutex> lock(c.pushMutex);
    push = c.push;
  }
  if (push) push->onQuit();
}

void shutdownAccounts() {
  Cloud& c = cloud();
  if (!c.initialized) return;
  c.shuttingDown = true;
  for (auto id : c.subs) core::EventBus::instance().unsubscribe(id);
  c.subs.clear();
  {
    // A completeLogin waiting on the upload prompt: answer "no" so it can finish.
    std::lock_guard<std::mutex> lock(c.promptMutex);
    if (c.prompt) c.prompt->set_value(false);
    c.prompt.reset();
  }
  if (c.google) c.google->cancelConnect();
  if (c.auth) c.auth->stop();
  {
    std::lock_guard<std::mutex> lock(c.pushMutex);
    if (c.push) c.push->stop();
    c.push.reset();
  }
  workers().stop();
  services().sync = nullptr;
  services().auth = nullptr;
  services().wakatime = nullptr;
  services().google = nullptr;
  services().supabase = nullptr;
  services().http = nullptr;
  c.auth.reset();
  c.wakatime.reset();
  c.google.reset();
  c.supabase.reset();
  c.http.reset();
  c.initialized = false;
}

}  // namespace shiba::ui
