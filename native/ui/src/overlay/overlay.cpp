// TimerOverlay.tsx + CornerTimers.tsx (variant 'overlay') + useOverlayPins.ts.
#include "shiba/ui/overlay.hpp"

#include <imgui_internal.h>
#include <nanosvg.h>
#include <nanosvgrast.h>
#include <stb_image.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <map>
#include <mutex>
#include <set>
#include <tuple>
#include <unordered_map>

#include "overlay_fonts.hpp"
#include "shiba/core/achievements.hpp"
#include "shiba/core/events.hpp"
#include "shiba/core/logic/time_math.hpp"
#include "shiba/core/main_queue.hpp"
#include "shiba/core/paths.hpp"
#include "shiba/core/stores/clock.hpp"
#include "shiba/core/stores/overlay_pins.hpp"
#include "shiba/core/stores/timers.hpp"
#include "shiba/core/time_util.hpp"
#include "shiba/ui/anim.hpp"
#include "shiba/ui/app_context.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/format.hpp"
#include "shiba/ui/icons.hpp"
#include "shiba/ui/theme.hpp"

namespace shiba::ui::overlay {
namespace {

using Clock = std::chrono::steady_clock;

int64_t steadyMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
}

int64_t wallMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch())
      .count();
}

// ---- CSS constants (overlay.css, cornerTimers.css) -------------------------------------

constexpr float kPadX = 12.0f, kPadY = 10.0f;  // .timer-overlay padding: 10px 12px
constexpr float kGap = 10.0f;                  // .timer-overlay / .corner-timers gap
constexpr float kCardW = 288.0f;               // .corner-timer / .timer-overlay__ach width
constexpr float kCardH = 58.0f;                // 40 content + 8+8 padding + 1+1 border
constexpr float kAchH = 55.0f;                 // 34.75 text column + 9+9 padding + 1+1 border
constexpr float kIdleOpacity = 0.32f;          // .corner-timer--overlay
constexpr double kHoverFadeS = 0.16;           // transition: opacity 160ms ease
constexpr double kCardInS = 0.3;               // corner-timer-in 0.3s
constexpr double kAchInS = 0.4;                // ach popup 0.4s
constexpr int64_t kAchVisibleMs = 5000;        // ACH_VISIBLE_MS
constexpr int64_t kInteractHoldMs = 600;       // TimerOverlay pointerup -> 600 ms

// ---- Textures owned by the overlay context ------------------------------------------------

struct OvTexture {
  ImTextureData* data = nullptr;
  int w = 0, h = 0;
};

std::vector<ImTextureData*> g_dying;
std::vector<ImTextureData*> g_uploading;

OvTexture makeTexture(int w, int h, const unsigned char* rgba) {
  auto* tex = new ImTextureData();
  tex->Create(ImTextureFormat_RGBA32, w, h);
  std::memcpy(tex->Pixels, rgba, static_cast<size_t>(w) * h * 4);
  tex->UseColors = true;
  tex->UsedRect = ImTextureRect{0, 0, static_cast<unsigned short>(w), static_cast<unsigned short>(h)};
  ImGui::RegisterUserTexture(tex);
  g_uploading.push_back(tex);
  return OvTexture{tex, w, h};
}

void releaseTexture(OvTexture& t) {
  if (t.data == nullptr) return;
  std::erase(g_uploading, t.data);
  t.data->WantDestroyNextFrame = true;
  g_dying.push_back(t.data);
  t.data = nullptr;
}

// Icons: the same SVG sources as ui/src/icons.cpp, rasterised for this context.
struct IconSource {
  const char* name;
  const char* svg;
};
constexpr IconSource kIconSources[] = {
#include "../icons_data.inc"
};
static_assert(std::size(kIconSources) == static_cast<size_t>(IconId::Count), "icons_data.inc out of sync");

std::map<std::tuple<int, int, ImU32>, OvTexture> g_icons;

std::string replaceAll(std::string s, std::string_view from, std::string_view to) {
  for (size_t p = s.find(from); p != std::string::npos; p = s.find(from, p + to.size())) s.replace(p, from.size(), to);
  return s;
}

float density() { return std::max(1.0f, ImGui::GetIO().DisplayFramebufferScale.x); }

void drawIconOv(ImDrawList* dl, IconId id, ImVec2 pos, float size, ImU32 color) {
  const int px = std::max(1, static_cast<int>(std::lround(size * density())));
  const char* svgSrc = kIconSources[static_cast<size_t>(id)].svg;
  const bool fixed = std::string_view(svgSrc).find("=\"#") != std::string_view::npos;
  const auto key = std::make_tuple(static_cast<int>(id), px, fixed ? (color | IM_COL32_A_MASK) : 0u);
  auto it = g_icons.find(key);
  if (it == g_icons.end()) {
    char hexColor[16];
    const ImU32 c = std::get<2>(key);
    std::snprintf(hexColor, sizeof hexColor, "#%02x%02x%02x", (c >> IM_COL32_R_SHIFT) & 0xFF,
                  (c >> IM_COL32_G_SHIFT) & 0xFF, (c >> IM_COL32_B_SHIFT) & 0xFF);
    std::string svg = replaceAll(svgSrc, "currentColor", c == 0 ? "#ffffff" : hexColor);
    OvTexture tex;
    if (NSVGimage* img = nsvgParse(svg.data(), "px", 96.0f)) {
      std::vector<unsigned char> pixels(static_cast<size_t>(px) * px * 4, 0);
      NSVGrasterizer* rast = nsvgCreateRasterizer();
      nsvgRasterize(rast, img, 0, 0, static_cast<float>(px) / std::max(1.0f, img->width), pixels.data(), px, px, px * 4);
      nsvgDeleteRasterizer(rast);
      nsvgDelete(img);
      tex = makeTexture(px, px, pixels.data());
    }
    it = g_icons.emplace(key, tex).first;
  }
  if (it->second.data == nullptr) return;
  const float d = density();
  pos = ImVec2(std::round(pos.x * d) / d, std::round(pos.y * d) / d);
  const ImU32 tint = fixed ? IM_COL32(255, 255, 255, (color >> IM_COL32_A_SHIFT) & 0xFF) : color;
  dl->AddImage(it->second.data->GetTexRef(), pos, ImVec2(pos.x + size, pos.y + size), ImVec2(0, 0), ImVec2(1, 1), tint);
}

// Covers: the timer image (or shiba-clock.png), centre-cropped and box-filtered
// down to the 40px circle at device resolution, so a large photo costs ~25 KB.
struct Cover {
  OvTexture tex;
  bool failed = false;
};
std::unordered_map<std::string, Cover> g_covers;
std::set<std::string> g_coversUsed;  // this frame

// Development runs point SHIBA_USER_DATA_DIR at a scratch copy, but stored image
// paths are absolute and name the real data folder. Map them into the scratch
// copy so a dev run never reads the real folder.
std::string localImagePath(const std::string& path) {
  const char* override = std::getenv(core::kUserDataEnvVar);
  if (override == nullptr || *override == '\0') return path;
  const core::EnvLookup noOverride = [](const char* name) -> std::optional<std::string> {
    if (std::strcmp(name, core::kUserDataEnvVar) == 0) return std::nullopt;
    const char* v = std::getenv(name);
    return (v && *v) ? std::optional<std::string>(v) : std::nullopt;
  };
  const auto real = core::resolveUserDataDir(core::currentOsKind(), noOverride);
  if (!real) return path;
  const std::string realStr = real->string();
  if (path.rfind(realStr, 0) == 0) return std::string(override) + path.substr(realStr.size());
  return path;
}

OvTexture loadCover(const std::string& file) {
  int w = 0, h = 0, n = 0;
  unsigned char* src = stbi_load(file.c_str(), &w, &h, &n, 4);
  if (src == nullptr) return {};
  const int side = std::min(w, h);
  const int ox = (w - side) / 2, oy = (h - side) / 2;
  const int out = std::max(1, std::min(side, static_cast<int>(std::lround(40.0f * density()))));
  std::vector<unsigned char> px(static_cast<size_t>(out) * out * 4);
  for (int y = 0; y < out; ++y) {
    const int sy0 = oy + y * side / out, sy1 = std::max(sy0 + 1, oy + (y + 1) * side / out);
    for (int x = 0; x < out; ++x) {
      const int sx0 = ox + x * side / out, sx1 = std::max(sx0 + 1, ox + (x + 1) * side / out);
      unsigned acc[4] = {0, 0, 0, 0};
      unsigned cnt = 0;
      for (int sy = sy0; sy < sy1; ++sy)
        for (int sx = sx0; sx < sx1; ++sx) {
          const unsigned char* p = src + (static_cast<size_t>(sy) * w + sx) * 4;
          for (int c = 0; c < 4; ++c) acc[c] += p[c];
          ++cnt;
        }
      for (int c = 0; c < 4; ++c) px[(static_cast<size_t>(y) * out + x) * 4 + c] = static_cast<unsigned char>(acc[c] / cnt);
    }
  }
  stbi_image_free(src);
  return makeTexture(out, out, px.data());
}

const OvTexture* cover(const std::optional<std::string>& imagePath) {
  static const std::string kDefault = ui::assetsDir() + "/images/shiba-clock.png";
  std::string file = imagePath ? localImagePath(*imagePath) : kDefault;
  g_coversUsed.insert(file);
  auto it = g_covers.find(file);
  if (it == g_covers.end()) {
    Cover c;
    c.tex = loadCover(file);
    c.failed = c.tex.data == nullptr;
    it = g_covers.emplace(file, c).first;
  }
  if (it->second.failed) {
    if (file == kDefault) return nullptr;
    return cover(std::nullopt);  // <img onError> -> defaultCover
  }
  return &it->second.tex;
}

// ---- Data (useOverlayPins + CornerTimers polling, event driven here) ---------------------

std::atomic<bool> g_dirty{true};
std::vector<Timer> g_timers;
std::vector<CountdownTimer> g_countdowns;
std::set<std::string> g_pins;

struct AchPopup {
  std::string key;
  AchievementDef def;
  int64_t shownAt = -1;  // steady ms of first draw
};
std::deque<AchPopup> g_ach;
int64_t g_achFrontDeadline = 0;  // TS: the 5 s timeout restarts whenever the list changes
int g_achSerial = 0;

std::mutex g_redrawMutex;
int64_t g_redrawAt = -1;

struct CardAnim {
  float opacity = kIdleOpacity;
  int64_t appearedAt = -1;
};
std::unordered_map<std::string, CardAnim> g_cardAnim;
int64_t g_lastFrameMs = 0;

std::vector<HitRect> g_hitRects;
bool g_forceHover = false;
bool g_pressed = false;
int64_t g_interactUntil = 0;
FontChoice g_fontChoice = FontChoice::System;
std::string g_fontLanguage;
bool g_subscribed = false;

void refresh() {
  if (!g_dirty.exchange(false)) return;
  auto db = app().db();
  if (!db) {
    g_timers.clear();
    g_countdowns.clear();
    g_pins.clear();
    return;
  }
  g_timers = core::listTimers(*db);
  g_countdowns = core::listCountdownTimers(*db);
  auto pins = core::listOverlayPins(*db);
  g_pins = std::set<std::string>(pins.begin(), pins.end());
}

void markDirty() {
  g_dirty = true;
  requestRedrawIn(0);
}

void addAchievements(const std::vector<std::string>& ids) {
  const int64_t stamp = steadyMs();
  int i = 0;
  for (const auto& id : ids) {
    for (const auto& def : core::achievementDefs()) {
      if (def.id != id) continue;
      g_ach.push_back(AchPopup{std::to_string(stamp) + "-" + std::to_string(i++) + "-" + id + "-" +
                                   std::to_string(++g_achSerial),
                               def, -1});
    }
  }
  g_achFrontDeadline = steadyMs() + kAchVisibleMs;
  requestRedrawIn(0);
}

// Achievement popups: the front one leaves 5 s after the list last changed,
// then the next one 5 s later, and so on (TimerOverlay's restarting timeout).
void pruneAchievements(int64_t nowSteady) {
  while (!g_ach.empty() && nowSteady >= g_achFrontDeadline) {
    g_ach.pop_front();
    g_achFrontDeadline += kAchVisibleMs;
  }
}

void subscribeOnce() {
  if (g_subscribed) return;
  g_subscribed = true;
  auto& bus = core::EventBus::instance();
  for (const char* topic : {core::topics::kTimersChanged, core::topics::kClockChanged,
                            core::topics::kOverlayPinsChanged, core::topics::kIdentityChanged,
                            core::topics::kSettingsChanged})
    bus.subscribe(topic, [](const nlohmann::json&) { markDirty(); });
  bus.subscribe(core::topics::kAchievementsUnlocked, [](const nlohmann::json& payload) {
    std::vector<std::string> ids;
    if (payload.is_array())
      for (const auto& v : payload)
        if (v.is_string()) ids.push_back(v.get<std::string>());
    if (ids.empty()) return;
    core::MainQueue::instance().post([ids] { addAchievements(ids); });
  });
}

struct Item {
  std::string key;
  bool isTimer = true;
  std::string id;
  std::string name;
  std::optional<std::string> imagePath;
  bool running = false;
  int64_t ms = 0;
};

std::vector<Item> pinnedItems(int64_t now) {
  std::vector<Item> items;
  for (const auto& t : g_timers) {
    std::string key = "t:" + t.id;
    if (!g_pins.count(key)) continue;
    items.push_back(Item{key, true, t.id, t.name, t.imagePath, t.runningSince.has_value(), core::currentElapsedMs(t, now)});
  }
  for (const auto& c : g_countdowns) {
    std::string key = "c:" + c.id;
    if (!g_pins.count(key)) continue;
    items.push_back(Item{key, false, c.id, c.name, std::nullopt, c.status == CountdownTimerStatus::Running,
                         core::currentRemainingMs(c, now)});
  }
  return items;
}

// ---- Actions ----------------------------------------------------------------------------------

// togglePlay(): applies the returned record right away so the icon flips this frame.
void togglePlay(const Item& item) {
  auto db = app().db();
  if (!db) return;
  if (item.isTimer) {
    auto updated = item.running ? core::pauseTimer(*db, item.id) : core::startTimer(*db, item.id);
    if (updated)
      for (auto& t : g_timers)
        if (t.id == item.id) t = *updated;
    // ipc 'timers:start' auto-pins (already pinned here, the overlay only shows pins).
  } else {
    auto updated = item.running ? core::pauseCountdownTimer(*db, item.id) : core::startCountdownTimer(*db, item.id);
    if (updated)
      for (auto& c : g_countdowns)
        if (c.id == item.id) c = *updated;
  }
  requestRedrawIn(0);
}

void setPinned(const std::string& key, bool pinned) {
  // Optimistic local update; the kOverlayPinsChanged reload confirms it.
  if (pinned) g_pins.insert(key);
  else g_pins.erase(key);
  if (auto db = app().db()) core::setOverlayPin(*db, key, pinned);
  requestRedrawIn(0);
}

// ---- Drawing helpers --------------------------------------------------------------------------

// ImGui 1.93 strokes closed shapes inside their outline by default, which is
// where a CSS border sits: AddRect gets the box itself.
ImU32 fade(ImU32 c, float a) { return withAlpha(c, a); }

// fillRoundedGradient with the whole fill at `alpha` (CSS opacity on the card;
// the shared helper keeps the vertices opaque).
void fillGradientAlpha(ImDrawList* dl, ImVec2 min, ImVec2 max, float rounding, ImU32 from, ImU32 to, float alpha) {
  const int v0 = dl->VtxBuffer.Size;
  dl->AddRectFilled(min, max, IM_COL32(255, 255, 255, static_cast<int>(std::clamp(alpha, 0.0f, 1.0f) * 255.0f + 0.5f)),
                    rounding);
  // linear-gradient(135deg): from the top-left corner's projection to the bottom-right's.
  const float w = max.x - min.x, h = max.y - min.y;
  const ImVec2 dir(0.70710678f, 0.70710678f);
  const float len = (w + h) * 0.70710678f;
  const ImVec2 c((min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f);
  const ImVec2 p0(c.x - dir.x * len * 0.5f, c.y - dir.y * len * 0.5f), p1(c.x + dir.x * len * 0.5f, c.y + dir.y * len * 0.5f);
  ImGui::ShadeVertsLinearColorGradientKeepAlpha(dl, v0, dl->VtxBuffer.Size, p0, p1, from | IM_COL32_A_MASK,
                                                to | IM_COL32_A_MASK);
}

bool roundButton(const char* id, ImVec2 min, float size) {
  ImGui::SetCursorScreenPos(min);
  return ImGui::InvisibleButton(id, ImVec2(size, size));
}

float animateTowards(float value, float target, float dtS, double durationS) {
  const float step = static_cast<float>(dtS / durationS) * (1.0f - kIdleOpacity);
  if (value < target) return std::min(target, value + step);
  return std::max(target, value - step);
}

void drawAchPopup(ImDrawList* dl, AchPopup& p, float y, int64_t nowSteady) {
  const Tokens& t = tokens();
  if (p.shownAt < 0) p.shownAt = nowSteady;
  const double age = static_cast<double>(nowSteady - p.shownAt) / 1000.0;
  const float in = ease(Ease::Spring, static_cast<float>(std::min(1.0, age / kAchInS)));
  if (age < kAchInS) requestRedrawIn(16);
  const float a = in;
  const float dx = (1.0f - in) * 18.0f;
  const ImVec2 min(kPadX + dx, y), max(kPadX + kCardW + dx, y + kAchH);
  drawShadow(dl, min, max, t.radiusMd, Shadow{t.shadowMd.offsetY, t.shadowMd.blur, fade(t.shadowMd.color, a)});
  dl->AddRectFilled(min, max, fade(t.surface, a), t.radiusMd);
  dl->AddRect(min, max, fade(t.border, a), t.radiusMd, 1.0f);
  // Badge: 32px, radius 10, accent gradient, category icon 16px.
  const ImVec2 bMin(min.x + 1 + 12, std::round(min.y + (kAchH - 32.0f) * 0.5f));
  const ImVec2 bMax(bMin.x + 32, bMin.y + 32);
  fillGradientAlpha(dl, bMin, bMax, 10.0f, t.accent, t.accent2, a);
  IconId catIcon = IconId::Timer;
  switch (p.def.category) {
    case AchievementCategory::Timers: catIcon = IconId::Timer; break;
    case AchievementCategory::TimerUsage: catIcon = IconId::Chart; break;
    case AchievementCategory::Tasks: catIcon = IconId::Checklist; break;
    case AchievementCategory::Devtools:
    case AchievementCategory::Coding: catIcon = IconId::Code; break;
    case AchievementCategory::Notes: catIcon = IconId::Note; break;
    case AchievementCategory::NoteCells: catIcon = IconId::Table; break;
    case AchievementCategory::Games: catIcon = IconId::Gamepad; break;
  }
  drawIconOv(dl, catIcon, ImVec2(bMin.x + 8, bMin.y + 8), 16.0f, fade(t.accentContrast, a));
  // Trophy: 15px circle at bottom/right -3px, #ffd76a, 2px surface ring, 9px icon #7a5b00.
  const ImVec2 tc(bMax.x + 3 - 7.5f, bMax.y + 3 - 7.5f);
  dl->AddCircleFilled(tc, 9.5f, fade(t.surface, a), 24);
  dl->AddCircleFilled(tc, 7.5f, fade(hex("#ffd76a"), a), 24);
  drawIconOv(dl, IconId::Trophy, ImVec2(tc.x - 4.5f, tc.y - 4.5f), 9.0f, fade(hex("#7a5b00"), a));
  // Text column: label 9.5px/700 uppercase .05em accent, 1px gap, title 13px/650.
  const float tx = bMax.x + 10.0f;
  const float colH = 9.5f * 1.5f + 1.0f + 13.0f * 1.5f;
  const float ty = min.y + (kAchH - colH) * 0.5f;
  ovDrawText(dl, ImVec2(tx, ty), "ACHIEVEMENT UNLOCKED", 9.5f, 700, fade(t.accent, a), 1.5f, 9.5f * 0.05f);
  const float maxW = max.x - 1 - 12 - tx;
  ovDrawText(dl, ImVec2(tx, ty + 9.5f * 1.5f + 1.0f), ovEllipsize(p.def.title, maxW, 13.0f, 650), 13.0f, 650,
             fade(t.textPrimary, a));
  g_hitRects.push_back(HitRect{min.x, min.y, max.x, max.y});
}

void drawCard(ImDrawList* dl, const Item& item, float y, int64_t nowSteady, float dtS) {
  const Tokens& t = tokens();
  CardAnim& anim = g_cardAnim[item.key];
  if (anim.appearedAt < 0) anim.appearedAt = nowSteady;
  const double age = static_cast<double>(nowSteady - anim.appearedAt) / 1000.0;
  const float in = ease(Ease::Spring, static_cast<float>(std::min(1.0, age / kCardInS)));
  if (age < kCardInS) requestRedrawIn(16);

  const ImVec2 baseMin(kPadX, y), baseMax(kPadX + kCardW, y + kCardH);
  const bool hovered = g_forceHover || ImGui::IsMouseHoveringRect(baseMin, baseMax, false);
  const float target = hovered ? 1.0f : kIdleOpacity;
  if (anim.opacity != target) {
    anim.opacity = animateTowards(anim.opacity, target, dtS, kHoverFadeS);
    requestRedrawIn(16);
  }
  const float a = anim.opacity * in;
  // corner-timer-in: from translateX(18px) scale(.97).
  const float dx = (1.0f - in) * 18.0f;
  const ImVec2 min(baseMin.x + dx, baseMin.y), max(baseMax.x + dx, baseMax.y);
  const float r = kCardH * 0.5f;

  ImGui::PushID(item.key.c_str());
  // Card body (click opens the timer in the app); the buttons drawn after it take priority.
  ImGui::SetCursorScreenPos(baseMin);
  ImGui::SetNextItemAllowOverlap();
  const bool bodyClicked = ImGui::InvisibleButton("body", ImVec2(kCardW, kCardH));

  drawShadow(dl, min, max, r, Shadow{t.shadowMd.offsetY, t.shadowMd.blur, fade(t.shadowMd.color, a)});
  dl->AddRectFilled(min, max, fade(t.surface, a), r);
  // .corner-timer--clickable:hover border: color-mix(accent 55%, transparent).
  const ImU32 border = hovered ? setAlpha(t.accent, 0.55f) : t.cardBorder;
  dl->AddRect(min, max, fade(border, a), r, 1.0f);

  // Cover: 40px circle.
  const ImVec2 cMin(min.x + 1 + 8, min.y + 1 + 8), cMax(cMin.x + 40, cMin.y + 40);
  if (const OvTexture* tex = cover(item.imagePath))
    dl->AddImageRounded(tex->data->GetTexRef(), cMin, cMax, ImVec2(0, 0), ImVec2(1, 1), fade(IM_COL32_WHITE, a), 20.0f);

  // Buttons: pin at the right (padding-right 12px), play 10px before it.
  const ImVec2 pinMin(max.x - 1 - 12 - 32, min.y + (kCardH - 32) * 0.5f);
  const ImVec2 playMin(pinMin.x - 10 - 32, pinMin.y);

  // Info column: name 13px/650 (max-width 130px), 2px gap, clock 12px.
  const float ix = cMax.x + 10.0f;
  const float colH = 13.0f * 1.5f + 2.0f + 12.0f * 1.5f;
  const float iy = cMin.y + (40.0f - colH) * 0.5f;
  const float nameW = std::min(130.0f, playMin.x - 10.0f - ix);
  ovDrawText(dl, ImVec2(ix, iy), ovEllipsize(item.name, nameW, 13.0f, 650), 13.0f, 650, fade(t.textPrimary, a));
  float clockX = ix;
  const float clockTop = iy + 13.0f * 1.5f + 2.0f;
  if (item.running) {
    // .corner-timer__dot: 7px accent with a 3px ring of accent at 35%. (The 1.6 s
    // pulse is not animated: it would need continuous frames.)
    const ImVec2 dc(ix + 3.5f, clockTop + 12.0f * 1.5f * 0.5f);
    dl->AddCircleFilled(dc, 6.5f, fade(setAlpha(t.accent, 0.35f), a), 20);
    dl->AddCircleFilled(dc, 3.5f, fade(t.accent, a), 16);
    clockX += 7.0f + 6.0f;
  }
  const ClockParts clock = formatClock(static_cast<double>(item.ms));
  ovDrawText(dl, ImVec2(clockX, clockTop), clock.hh + ":" + clock.mm + ":" + clock.ss, 12.0f, 400,
             fade(t.textTertiary, a));

  // Play / pause: accent gradient, hover opacity .85.
  const bool playClicked = roundButton("play", playMin, 32.0f);
  const bool playHover = ImGui::IsItemHovered();
  const float pa = a * (playHover ? 0.85f : 1.0f);
  fillGradientAlpha(dl, playMin, ImVec2(playMin.x + 32, playMin.y + 32), 16.0f, t.accent, t.accent2, pa);
  drawIconOv(dl, item.running ? IconId::Pause : IconId::Play, ImVec2(playMin.x + 8.5f, playMin.y + 8.5f), 15.0f,
             fade(t.accentContrast, pa));

  // Pin (always active here: the overlay shows pinned timers only).
  // .corner-timer__pin:hover (0,2,0) outranks .corner-timer__pin--active (0,1,0)
  // for background and colour; the accent border stays.
  const bool pinClicked = roundButton("pin", pinMin, 32.0f);
  const bool pinHover = ImGui::IsItemHovered();
  const ImVec2 pinMax(pinMin.x + 32, pinMin.y + 32);
  dl->AddRectFilled(pinMin, pinMax, fade(pinHover ? t.surfaceHover : t.accent, a), 16.0f);
  dl->AddRect(pinMin, pinMax, fade(t.accent, a), 16.0f,
              1.0f);
  drawIconOv(dl, IconId::Pin, ImVec2(pinMin.x + 9, pinMin.y + 9), 14.0f,
             fade(pinHover ? t.textPrimary : t.accentContrast, a));
  ImGui::PopID();

  g_hitRects.push_back(HitRect{baseMin.x, baseMin.y, baseMax.x, baseMax.y});

  if (playClicked) {
    togglePlay(item);
  } else if (pinClicked) {
    setPinned(item.key, false);
  } else if (bodyClicked) {
    core::EventBus::instance().publish(core::topics::kOverlayOpenTimer,
                                       {{"kind", item.isTimer ? "timer" : "countdown"}, {"id", item.id}});
  }
}

}  // namespace

// ---- Public API ---------------------------------------------------------------------------------

ImGuiContext* createContext() {
  ImGuiContext* prev = ImGui::GetCurrentContext();
  ImGuiContext* ctx = ImGui::CreateContext();
  ImGui::SetCurrentContext(ctx);
  ImGuiIO& io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.LogFilename = nullptr;
  io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
  ImGuiStyle& style = ImGui::GetStyle();
  style.WindowPadding = ImVec2(0, 0);
  style.WindowBorderSize = 0.0f;
  style.ItemSpacing = ImVec2(0, 0);
  g_fontChoice = app().settings().font;
  g_fontLanguage = app().language();
  buildOverlayFonts(g_fontChoice, g_fontLanguage);
  subscribeOnce();
  g_dirty = true;
  ImGui::SetCurrentContext(prev);
  return ctx;
}

void destroyContext(ImGuiContext* ctx) {
  if (ctx == nullptr) return;
  ImGuiContext* prev = ImGui::GetCurrentContext();
  ImGui::SetCurrentContext(ctx);
  auto drop = [](ImTextureData* t) {
    ImGui::UnregisterUserTexture(t);
    delete t;
  };
  for (auto& [k, tex] : g_icons)
    if (tex.data) drop(tex.data);
  for (auto& [k, c] : g_covers)
    if (c.tex.data) drop(c.tex.data);
  for (ImTextureData* t : g_dying) drop(t);
  g_icons.clear();
  g_covers.clear();
  g_dying.clear();
  g_uploading.clear();
  g_cardAnim.clear();
  releaseOverlayFonts();
  ImGui::DestroyContext(ctx);
  ImGui::SetCurrentContext(prev == ctx ? nullptr : prev);
}

void beginFrame() {
  refresh();
  const AppSettings& s = app().settings();
  if (s.font != g_fontChoice || ((app().language() == "zh") != (g_fontLanguage == "zh"))) {
    g_fontChoice = s.font;
    g_fontLanguage = app().language();
    buildOverlayFonts(g_fontChoice, g_fontLanguage);
  }
}

FrameResult draw() {
  FrameResult out;
  g_hitRects.clear();
  const int64_t nowSteady = steadyMs();
  const int64_t now = wallMs();
  const float dtS = g_lastFrameMs > 0 ? std::min(0.1f, static_cast<float>(nowSteady - g_lastFrameMs) / 1000.0f) : 0.0f;
  g_lastFrameMs = nowSteady;

  // TimerOverlay's interacting flag: set on press, cleared 600 ms after release.
  ImGuiIO& io = ImGui::GetIO();
  if (io.MouseClicked[0]) {
    g_pressed = true;
    g_interactUntil = 0;
  }
  if (io.MouseReleased[0] && g_pressed) {
    g_pressed = false;
    g_interactUntil = nowSteady + kInteractHoldMs;
  }

  pruneAchievements(nowSteady);
  if (!g_ach.empty()) requestRedrawIn(static_cast<int>(std::max<int64_t>(1, g_achFrontDeadline - nowSteady)));

  const ImGuiViewport* vp = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(vp->Pos);
  ImGui::SetNextWindowSize(vp->Size);
  ImGui::Begin("##timer-overlay", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoMove |
                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoScrollWithMouse |
                   ImGuiWindowFlags_NoFocusOnAppearing);
  ImDrawList* dl = ImGui::GetWindowDrawList();

  float y = kPadY;
  bool any = false;
  for (auto& p : g_ach) {
    if (any) y += kGap;
    drawAchPopup(dl, p, y, nowSteady);
    y += kAchH;
    any = true;
  }
  const auto items = pinnedItems(now);
  std::set<std::string> live;
  int64_t nextTick = -1;
  for (const auto& item : items) {
    if (any) y += kGap;
    drawCard(dl, item, y, nowSteady, dtS);
    y += kCardH;
    any = true;
    live.insert(item.key);
    if (item.running) {
      // The displayed second changes at the next whole second of this value.
      const int64_t phase = item.isTimer ? (1000 - (item.ms % 1000)) : (item.ms % 1000 + 1);
      if (nextTick < 0 || phase < nextTick) nextTick = phase;
    }
  }
  std::erase_if(g_cardAnim, [&](const auto& kv) { return !live.count(kv.first); });
  // Covers of timers no longer pinned are freed.
  for (auto it = g_covers.begin(); it != g_covers.end();) {
    if (g_coversUsed.count(it->first)) {
      ++it;
      continue;
    }
    releaseTexture(it->second.tex);
    it = g_covers.erase(it);
  }
  g_coversUsed.clear();
  ImGui::End();

  if (nextTick >= 0) requestRedrawIn(static_cast<int>(std::max<int64_t>(nextTick, 50) + 5));
  out.contentHeight = any ? y + kPadY : kPadY * 2;
  out.hitRects = g_hitRects;
  return out;
}

void endFrame() {
  for (size_t i = 0; i < g_uploading.size();) {
    ImTextureData* t = g_uploading[i];
    if (t->Status == ImTextureStatus_OK) {
      t->DestroyPixels();
      g_uploading.erase(g_uploading.begin() + static_cast<long>(i));
    } else {
      ++i;
    }
  }
  for (size_t i = 0; i < g_dying.size();) {
    ImTextureData* t = g_dying[i];
    if (t->Status == ImTextureStatus_Destroyed) {
      ImGui::UnregisterUserTexture(t);
      delete t;
      g_dying.erase(g_dying.begin() + static_cast<long>(i));
    } else {
      ++i;
    }
  }
}

void init() { subscribeOnce(); }

bool hasContent() {
  refresh();
  pruneAchievements(steadyMs());
  if (!g_ach.empty()) return true;
  for (const auto& t : g_timers)
    if (g_pins.count("t:" + t.id)) return true;
  for (const auto& c : g_countdowns)
    if (g_pins.count("c:" + c.id)) return true;
  return false;
}

void requestRedrawIn(int ms) {
  const int64_t at = steadyMs() + std::max(0, ms);
  std::lock_guard lock(g_redrawMutex);
  if (g_redrawAt < 0 || at < g_redrawAt) g_redrawAt = at;
}

int takeRedrawTimeout() {
  std::lock_guard lock(g_redrawMutex);
  if (g_redrawAt < 0) return -1;
  const int64_t left = g_redrawAt - steadyMs();
  if (left <= 0) {
    g_redrawAt = -1;
    return 0;
  }
  return static_cast<int>(left);
}

const std::vector<HitRect>& lastHitRects() { return g_hitRects; }

bool isInteracting() { return g_pressed || (g_interactUntil != 0 && steadyMs() < g_interactUntil); }

void setForceHover(bool on) { g_forceHover = on; }

void showAchievementPopup(const std::string& achievementId) { addAchievements({achievementId}); }

}  // namespace shiba::ui::overlay
