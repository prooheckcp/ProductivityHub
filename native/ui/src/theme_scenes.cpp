// Scene registry and frame pacing for the animated effect themes
// (components/DecorationOverlay.tsx + theme/themes/*.tsx).
//
// Pacing (plan rule 3.11): while a scene is on screen and the window has focus we
// ask for the next frame 16 ms out (60 fps cap). Unfocused or paused: the scene
// keeps drawing its frozen state whenever something else causes a frame, and asks
// for none itself, so the loop goes back to sleeping. Hidden or minimised windows
// render nothing at all (app/src/main.cpp), so no request is ever renewed and the
// CPU is idle by the next loop iteration.
//
// Environment (development only):
//   SHIBA_SCENE_TIME=<seconds>  pre-runs a freshly started scene that long (off
//                               screen, at 30 steps/s) so screenshots show it
//                               populated instead of at t=0.
//   SHIBA_SCENE_STATS=1         logs the scene's vertex count and draw time once a second.
//   SHIBA_SCENE_IGNORE_FOCUS=1  keep animating while unfocused (CPU measurements
//                               from a terminal, where the window may not get focus).
#include "shiba/ui/theme_scenes.hpp"

#include <imgui_internal.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

#include "shiba/ui/redraw.hpp"
#include "shiba/ui/theme.hpp"

namespace shiba::ui {

namespace {
int sceneFrameIntervalMs() {
  static const int ms = [] {
    const char* v = std::getenv("SHIBA_SCENE_FPS");
    const int fps = v ? std::atoi(v) : 60;
    return fps > 0 ? std::max(8, 1000 / fps) : 16;
  }();
  return ms;
}
}  // namespace

namespace {

std::map<std::string, ThemeSceneFn>& scenes() {
  static std::map<std::string, ThemeSceneFn> m;
  return m;
}

struct Runtime {
  std::string activeId;
  double time = 0.0;
  bool userPaused = false;
};
Runtime g_rt;

bool screenshotMode() {
  static const bool on = [] {
    const char* v = std::getenv("SHIBA_SCREENSHOT");
    return v != nullptr && *v != '\0';
  }();
  return on;
}

bool sceneStats() {
  static const bool on = std::getenv("SHIBA_SCENE_STATS") != nullptr;
  return on;
}

bool ignoreFocus() {
  static const bool on = [] {
    const char* v = std::getenv("SHIBA_SCENE_IGNORE_FOCUS");
    return v != nullptr && std::strcmp(v, "1") == 0;
  }();
  return on;
}

double warmupSeconds() {
  static const double s = [] {
    const char* v = std::getenv("SHIBA_SCENE_TIME");
    return v != nullptr ? std::max(0.0, std::atof(v)) : 0.0;
  }();
  return s;
}

// backgroundInput.ts isBackgroundEvent(): the press counts only when it landed
// on layout chrome. In ImGui terms: no widget under the pointer (as of last
// frame) and the window under it is the content area itself (or nothing), not
// the sidebar, a popup, a modal or a floating widget.
bool pressOnBackground() {
  ImGuiContext& g = *GImGui;
  if (ImGui::IsAnyItemHovered() || ImGui::IsAnyItemActive()) return false;
  ImGuiWindow* hw = g.HoveredWindow;
  if (hw == nullptr) return true;
  return hw == hw->RootWindow && std::strcmp(hw->Name, "##content") == 0;
}

// Runs a scene off screen into a throwaway draw list.
void warmUp(const ThemeSceneFn& fn, ImVec2 min, ImVec2 max, double seconds, double& time) {
  ImDrawList scratch(ImGui::GetDrawListSharedData());
  constexpr float kStep = 1.0f / 30.0f;
  const int steps = static_cast<int>(seconds / kStep);
  for (int i = 0; i < steps; ++i) {
    scratch._ResetForNewFrame();
    scratch.PushTexture(ImGui::GetIO().Fonts->TexRef);
    scratch.PushClipRect(min, max);
    SceneFrame f{&scratch, min, max, time, kStep};
    f.restarted = false;
    fn(f);
    time += kStep;
  }
  scratch._ClearFreeMemory();
}

}  // namespace

void registerThemeScene(const std::string& id, ThemeSceneFn fn) { scenes()[id] = std::move(fn); }
bool hasThemeScene(const std::string& id) { return scenes().count(id) != 0; }

void setScenesPaused(bool paused) {
  if (g_rt.userPaused == paused) return;
  g_rt.userPaused = paused;
  if (!paused) requestRedraw();
}
bool scenesPaused() { return g_rt.userPaused; }

bool drawActiveThemeScene(ImDrawList* dl, ImVec2 min, ImVec2 max) {
  const Gradient* g = tokens().gradient;
  if (g == nullptr || g->decoration.empty()) {
    g_rt.activeId.clear();
    return false;
  }
  auto it = scenes().find(g->decoration);
  if (it == scenes().end()) {
    g_rt.activeId.clear();
    return false;
  }
  const ImGuiIO& io = ImGui::GetIO();
  const bool screenshot = screenshotMode();
  // The screenshot window is hidden and never focused; it always animates.
  const bool paused = !screenshot && (g_rt.userPaused || (io.AppFocusLost && !ignoreFocus()));

  SceneFrame f{dl, min, max, 0.0, 0.0f};
  f.paused = paused;
  if (g_rt.activeId != g->decoration) {
    g_rt.activeId = g->decoration;
    g_rt.time = 0.0;
    f.restarted = true;
  }
  // Live frames: real elapsed time, clamped so a frame after a pause or a stall
  // does not teleport everything. Screenshot frames use the fixed 0.1 s step.
  float dt = paused ? 0.0f : io.DeltaTime;
  if (!screenshot) dt = std::min(dt, 0.1f);
  if (f.restarted) dt = 0.0f;

  if (ImGui::IsMousePosValid(&io.MousePos) && io.MousePos.x >= min.x && io.MousePos.y >= min.y && io.MousePos.x < max.x &&
      io.MousePos.y < max.y) {
    f.mouse = io.MousePos;
  }
  if (!paused && io.MouseClicked[ImGuiMouseButton_Left]) {
    f.mouseDown = true;
    f.backgroundMouseDown = pressOnBackground();
  }

  dl->PushClipRect(min, max, true);
  if (f.restarted && warmupSeconds() > 0.0) {
    // Mount first so the scene builds its state, then pre-run it.
    SceneFrame mount = f;
    mount.dl = dl;
    ImDrawList scratch(ImGui::GetDrawListSharedData());
    scratch._ResetForNewFrame();
    scratch.PushTexture(io.Fonts->TexRef);
    scratch.PushClipRect(min, max);
    mount.dl = &scratch;
    mount.mouseDown = mount.backgroundMouseDown = false;
    it->second(mount);
    scratch._ClearFreeMemory();
    warmUp(it->second, min, max, warmupSeconds(), g_rt.time);
    f.restarted = false;
  }
  f.time = g_rt.time;
  f.dt = dt;
  const int vtx0 = dl->VtxBuffer.Size;
  const auto t0 = std::chrono::steady_clock::now();
  it->second(f);
  if (sceneStats()) {
    static double usSum = 0;
    static int usCount = 0;
    usSum += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
    ++usCount;
    if (ImGui::GetFrameCount() % 60 == 0 || ImGui::GetFrameCount() == 8) {
      std::fprintf(stderr, "[scene] %s: %d vertices, %.0f us/frame\n", g->decoration.c_str(), dl->VtxBuffer.Size - vtx0,
                   usSum / usCount);
      usSum = 0;
      usCount = 0;
    }
  }
  g_rt.time += dt;
  dl->PopClipRect();

  // Up to 60 fps (SHIBA_SCENE_FPS overrides). Measured on an M-series Mac in
  // Release: ~10% CPU while a scene animates in a focused, visible window; 30 fps
  // measured the same because presentation is vsync-paced, so 60 is kept.
  if (!paused && !screenshot) requestRedrawIn(sceneFrameIntervalMs());
  return true;
}

}  // namespace shiba::ui
