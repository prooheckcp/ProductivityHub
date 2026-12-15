// features/settings/WakaTimeImportCard.tsx + .css, with the store side of
// src/main/wakatimeImport.ts (firstTrackedDate, saveImportedDays, the pending
// state and the API key held in the secret store while an import is pending).
#include <atomic>
#include <cstdio>
#include <ctime>
#include <limits>

#include "../../accounts/accounts.hpp"
#include "../../accounts/styled_controls.hpp"
#include "settings_parts.hpp"
#include "shiba/core/main_queue.hpp"
#include "shiba/core/stores/app_usage.hpp"
#include "shiba/core/stores/code_sessions.hpp"
#include "shiba/core/stores/imported_coding.hpp"
#include "shiba/core/stores/timers.hpp"
#include "shiba/core/time_util.hpp"
#include "shiba/net/wakatime.hpp"
#include "shiba/ui/services.hpp"
#include "shiba/ui/widgets.hpp"

namespace shiba::ui::settings {
namespace {

constexpr const char* kApiKeyUrl = "https://wakatime.com/api-key";

struct WakaState {
  shiba::WakaTimeImportState state;
  std::string apiKey;
  bool busy = false;
  bool bootstrapped = false;
  std::string bootstrappedFor;  // auth key the bootstrap ran for
};
WakaState g_wk;
// Polling loops check this so leaving the page stops them ("paused").
std::atomic<bool> g_mounted{false};

// "Dec 8, 2026" (toLocaleDateString(undefined, {year:'numeric', month:'short', day:'numeric'})).
std::string formatDay(const std::string& date) {
  int y = 0, m = 0, d = 0;
  if (std::sscanf(date.c_str(), "%d-%d-%d", &y, &m, &d) != 3 || !y || !m || !d || m > 12) return date;
  static const char* months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  return std::string(months[m - 1]) + " " + std::to_string(d) + ", " + std::to_string(y);
}

// The earliest moment this app recorded anything for the current identity.
std::string firstTrackedDate(core::Database& db) {
  int64_t earliest = std::numeric_limits<int64_t>::max();
  for (const auto& s : core::listCodingSessions(db)) earliest = std::min(earliest, s.startedAt);
  for (const auto& s : core::listAppUsageSessions(db)) earliest = std::min(earliest, s.startedAt);
  for (const auto& s : core::listTimerSessions(db)) earliest = std::min(earliest, s.startedAt);
  return core::localDateKey(earliest == std::numeric_limits<int64_t>::max() ? core::nowMs() : earliest);
}

void setLocal(const shiba::WakaTimeImportState& s) {
  g_wk.state = s;
  requestRedraw();
}

// markImportPending(dumpId, percent)
void markImportPending(const std::optional<std::string>& dumpId, double percent) {
  auto db = app().db();
  shiba::WakaTimeImportState next;
  next.status = WakaTimeImportStatus::Pending;
  next.dumpId = dumpId;
  next.percent = percent;
  next.startedAt = core::nowMs();
  if (db) {
    const auto existing = core::getWakaTimeImportState(*db);
    if (existing.status == WakaTimeImportStatus::Pending) next.startedAt = existing.startedAt;
    core::setWakaTimeImportState(*db, next);
  }
  if (g_mounted) {
    if (g_wk.state.status == WakaTimeImportStatus::Pending) next.startedAt = g_wk.state.startedAt;
    setLocal(next);
  }
}

void fail(const std::string& message) {
  if (message == "paused") return;  // left the page; the dump keeps building
  if (auto db = app().db()) {
    shiba::WakaTimeImportState e;
    e.status = WakaTimeImportStatus::Error;
    e.message = message;
    core::setWakaTimeImportState(*db, e);
  }
  if (auto* w = services().wakatime) w->clearStoredKey();
  shiba::WakaTimeImportState e;
  e.status = WakaTimeImportStatus::Error;
  e.message = message;
  if (g_mounted) setLocal(e);
}

void finish(const net::WakaTimeFinishResponse& r) {
  if (auto db = app().db()) {
    // Replaces rather than appends, so a retry never double-counts.
    core::replaceImportedCodingDays(*db, r.days);
    shiba::WakaTimeImportState done;
    done.status = WakaTimeImportStatus::Done;
    done.summary = r.summary;
    core::setWakaTimeImportState(*db, done);
  }
  if (auto* w = services().wakatime) w->clearStoredKey();
  shiba::WakaTimeImportState done;
  done.status = WakaTimeImportStatus::Done;
  done.summary = r.summary;
  if (g_mounted) setLocal(done);
}

// Worker-side progress: hop to the UI thread, which also notices a left page.
net::WakaTimeProgress progressCallback() {
  return [](const std::optional<std::string>& dumpId, double percent) {
    core::MainQueue::instance().post([dumpId, percent] {
      if (currentRoute().screen != "settings") g_mounted = false;
      markImportPending(dumpId, percent);
    });
  };
}

void bootstrap() {
  auto db = app().db();
  if (!db) return;
  setLocal(core::getWakaTimeImportState(*db));
  if (!accounts::isSignedIn() || accounts::screenshotMode()) return;
  net::WakaTimeImportClient* w = services().wakatime;
  if (!w) return;
  const shiba::WakaTimeImportState local = g_wk.state;
  const std::string first = firstTrackedDate(*db);
  g_wk.busy = local.status == WakaTimeImportStatus::Pending;
  accounts::runAsync([w, local, first] {
    // Trust the server about whether an import already happened.
    if (local.status != WakaTimeImportStatus::Done) {
      auto remote = w->fetchImportStatus();
      if (remote.value && remote.value->imported && remote.value->summary) {
        auto summary = *remote.value->summary;
        core::MainQueue::instance().post([summary] {
          shiba::WakaTimeImportState done;
          done.status = WakaTimeImportStatus::Done;
          done.summary = summary;
          g_wk.busy = false;
          if (g_mounted) setLocal(done);
        });
        return;
      }
    }
    if (local.status != WakaTimeImportStatus::Pending) {
      core::MainQueue::instance().post([] { g_wk.busy = false; });
      return;
    }
    auto key = w->readStoredKey();
    if (!key) {
      core::MainQueue::instance().post([] {
        g_wk.busy = false;
        fail("The import was interrupted. Paste your API key to start again.");
      });
      return;
    }
    auto result = w->resumeImport(*key, first, local.dumpId, progressCallback(), [] { return g_mounted.load(); });
    core::MainQueue::instance().post([result] {
      g_wk.busy = false;
      if (result.value) finish(*result.value);
      else fail(result.error.value_or("Import failed."));
    });
  });
}

void handleImport() {
  const std::string key = accounts::trim(g_wk.apiKey);
  net::WakaTimeImportClient* w = services().wakatime;
  auto db = app().db();
  if (key.empty() || !w || !db) return;
  g_wk.busy = true;
  shiba::WakaTimeImportState pending;
  pending.status = WakaTimeImportStatus::Pending;
  pending.startedAt = core::nowMs();
  setLocal(pending);
  // beginImport: keep the key while the dump builds, mark pending.
  w->storeKeyForPendingImport(key);
  markImportPending(std::nullopt, 0);
  const std::string first = firstTrackedDate(*db);
  accounts::runAsync([w, key, first] {
    auto result = w->runImport(key, first, progressCallback(), [] { return g_mounted.load(); });
    core::MainQueue::instance().post([result] {
      g_wk.busy = false;
      if (result.value) {
        finish(*result.value);
        g_wk.apiKey.clear();
      } else {
        fail(result.error.value_or("Import failed."));
      }
    });
  });
}

void applyDebug() {
  if (accounts::debugStateIs("wakatime.done")) {
    g_wk.state.status = WakaTimeImportStatus::Done;
    shiba::WakaTimeImportSummary s;
    s.days = 412;
    s.totalMs = 523LL * 3600000 + 17 * 60000;
    s.skippedMs = 3LL * 3600000 + 5 * 60000;
    s.cutoffDate = "2026-07-01";
    s.topLanguages = {{"TypeScript", 210LL * 3600000}, {"C++", 120LL * 3600000}, {"Python", 64LL * 3600000}};
    g_wk.state.summary = s;
  } else if (accounts::debugStateIs("wakatime.pending")) {
    g_wk.state.status = WakaTimeImportStatus::Pending;
    g_wk.state.percent = 42;
  }
}

TextStyle subStyle() {
  TextStyle s = tokens().type.secondary;
  s.wrap = true;
  return s;
}

}  // namespace

// Called by the Settings screen every frame it is shown.
void wakaTimeImportCard() {
  const accounts::AuthView& a = accounts::auth();
  // Nothing to offer without an account backend.
  if (!a.supabaseEnabled && !accounts::debugStateIs("wakatime")) return;
  const Tokens& t = tokens();

  // Mount / auth change: bootstrap again (useEffect on [isAuthenticated]).
  const std::string authKey = accounts::isSignedIn() ? a.user->id : "-";
  if (!g_mounted || g_wk.bootstrappedFor != authKey) {
    g_mounted = true;
    g_wk.bootstrappedFor = authKey;
    if (accounts::debugStateIs("wakatime")) applyDebug();
    else bootstrap();
  }

  beginCard("wakatime");
  sectionTitle(IconId::Chart, 16.0f, "Import your history from WakaTime");
  sectionDescription(
      "Already tracked your coding time with WakaTime? Bring those hours across so your languages and leaderboard rank "
      "include everything you did before Shiba Track. Only days from before you started using Shiba Track are imported, "
      "so nothing is counted twice.");
  // (.wakatime__* blocks have margin-top .75rem, collapsing into the 18px above.)
  const auto& st = g_wk.state;
  if (st.status == WakaTimeImportStatus::Done && st.summary) {
    const auto& s = *st.summary;
    TextStyle hs = t.type.stat;
    hs.wrap = true;
    text(formatDuration(static_cast<double>(s.totalMs)) + " imported across " + std::to_string(s.days) + " days", hs);
    gap(space::x2);
    text("Covers everything before " + formatDay(s.cutoffDate) + ".", subStyle());
    if (!s.topLanguages.empty()) {
      gap(space::x3);
      for (size_t i = 0; i < s.topLanguages.size(); ++i) {
        if (i) {
          // Hairline between rows (list rows sit flush).
          const ImVec2 lp = ImGui::GetCursorScreenPos();
          const float lw = ImGui::GetContentRegionAvail().x;
          gap(3);
          ImGui::GetWindowDrawList()->AddLine(ImVec2(lp.x, lp.y + 3.5f), ImVec2(lp.x + lw, lp.y + 3.5f), t.hairline);
          gap(3);
        }
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float w = ImGui::GetContentRegionAvail().x;
        TextStyle ls = t.type.body;
        TextStyle vs = t.type.statSmall;
        vs.size = ls.size;
        vs.lineHeight = ls.lineHeight;
        vs.color = t.textSecondary;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        drawText(dl, p, s.topLanguages[i].language, ls);
        const std::string d = formatDuration(static_cast<double>(s.topLanguages[i].ms));
        drawText(dl, ImVec2(std::round(p.x + w - textSize(d, vs).x), p.y), d, vs);
        ImGui::Dummy(ImVec2(w, lineBox(ls)));
      }
    }
    if (s.skippedMs > 0) {
      gap(space::x2);
      text(formatDuration(static_cast<double>(s.skippedMs)) +
               " was in languages Shiba Track doesn't track, so it was left out.",
           subStyle());
    }
  } else if (st.status == WakaTimeImportStatus::Pending || g_wk.busy) {
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    // Progress (DESIGN.md "progressBar"): 6px fillSubtle track, accent-sheen fill.
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + 6), t.fillSubtle, 3.0f);
    const float pct = st.status == WakaTimeImportStatus::Pending ? std::max(5.0, st.percent) : 5.0;
    const float fw = tween(ImGui::GetID("##wk-bar"), static_cast<float>(pct) / 100.0f * w, 400, Ease::Ease);
    fillAccentSheen(dl, p, ImVec2(p.x + fw, p.y + 6), 3.0f);
    ImGui::Dummy(ImVec2(w, 6));
    gap(10);
    std::string msg = "WakaTime is packing up your history";
    if (st.status == WakaTimeImportStatus::Pending && st.percent > 0)
      msg += " — " + std::to_string(static_cast<int>(std::lround(st.percent))) + "%";
    msg += ". This usually takes a few minutes. You can leave this page; we'll pick it back up when you return.";
    text(msg, subStyle());
  } else if (!accounts::isSignedIn()) {
    text("Sign in to your Shiba Track account to import your history.", subStyle());
  } else {
    // .wakatime__form: input (flex 1 1 16rem) + primary button, gap .5rem.
    const std::string label = "Import my history";
    ButtonOptions bo;
    bo.variant = ButtonVariant::Primary;
    bo.disabled = accounts::trim(g_wk.apiKey).empty();
    const ImVec2 bs = buttonSize(label, bo);
    accounts::InputStyle is;
    is.placeholder = "Paste your WakaTime API key";
    is.fontSize = t.type.body.size;
    is.padding = ImVec2(12.0f, (t.controlH - 2 - is.fontSize * is.lineHeight) * 0.5f);
    is.radius = t.radiusMd;
    is.width = ImGui::GetContentRegionAvail().x - bs.x - space::x2;
    const ImVec2 p = ImGui::GetCursorScreenPos();
    bool enter = false;
    accounts::styledInput("##wakatime-key", &g_wk.apiKey, is, &enter);
    const float ih = accounts::styledInputHeight(is);
    ImGui::SetCursorScreenPos(ImVec2(p.x + is.width + space::x2, std::round(p.y + (ih - bs.y) * 0.5f)));
    if (button(label + "##wk-import", bo) || enter) handleImport();
    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + ih));
    ImGui::Dummy(ImVec2(1, 0));
    gap(10);
    // .wakatime__link
    const char* link = "Where do I find my API key?";
    const ImVec2 lp = ImGui::GetCursorScreenPos();
    TextStyle lks = t.type.secondary;
    lks.color = t.accentText;
    lks.weight = 500;
    const ImVec2 lsz = textSize(link, lks);
    accounts::BoxState ls = accounts::boxButton("##wk-link", lsz);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    drawText(dl, lp, link, lks);
    if (ls.hovered) {
      const float uy = std::round(lp.y + lsz.y * 0.5f + lks.size * 0.45f) + 0.5f;
      dl->AddLine(ImVec2(lp.x, uy), ImVec2(lp.x + lsz.x, uy), setAlpha(t.accentText, 0.6f), 1.0f);
    }
    if (ls.clicked) accounts::openUrl(kApiKeyUrl);
    if (st.status == WakaTimeImportStatus::Error) {
      gap(10);
      TextStyle es = t.type.secondary;
      es.color = t.danger;
      es.wrap = true;
      text(st.message, es);
    }
  }
  endCard();
  gap(space::x4);
}

// The Settings screen calls this when it notices it was left and came back
// (React unmount/remount): the next draw bootstraps again.
void wakaTimeCardUnmounted() {
  g_mounted = false;
  g_wk.bootstrappedFor.clear();
}

}  // namespace shiba::ui::settings
