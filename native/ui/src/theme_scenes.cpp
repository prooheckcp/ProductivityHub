// Scene registry and frame pacing for the animated effect themes
// (components/DecorationOverlay.tsx + theme/themes/*.tsx).
//
// Pacing (plan rule 3.11): while a scene is on screen and the window has focus we
// ask for the next frame 16 ms out (60 fps cap; 30 fps once the user has not
// touched the app for 10 s, held after 3 minutes). Unfocused or paused: the scene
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
#include <vector>

#include "shiba/ui/app_context.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/theme.hpp"

namespace shiba::ui {

namespace {
// Nobody touching the app: half the frame rate after a few seconds, and the
// scene holds still after some minutes (not in wallpaper mode, which is for
// watching it). Any input brings it back with the next frame.
constexpr int64_t kCalmAfterMs = 10 * 1000;
constexpr int64_t kHoldAfterMs = 3 * 60 * 1000;

int sceneFrameIntervalMs() {
  static const int forced = [] {
    const char* v = std::getenv("SHIBA_SCENE_FPS");
    const int fps = v ? std::atoi(v) : 0;
    return fps > 0 ? std::max(8, 1000 / fps) : 0;
  }();
  if (forced > 0) return forced;
  return msSinceUserInput() > kCalmAfterMs ? 33 : 16;
}

bool sceneHeld() { return msSinceUserInput() > kHoldAfterMs && !app().wallpaperOnly; }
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
  // Scene-frame signal.
  uint64_t frameCounter = 0;
  int advancedFrame = -1;  // ImGui frame that last produced a new scene image
  // Repeat calls within one ImGui frame replay the first call's output.
  int drawnFrame = -1;
  ImDrawList* srcDl = nullptr;
  int srcCmd0 = 0, srcIdx0 = 0;
  ImVec2 srcMin{0, 0}, srcMax{0, 0};
  int replayWantedUntil = -1;  // keep a private copy while repeats keep happening
};
Runtime g_rt;

// The scene's draw output, unindexed per draw command so it can be appended to
// any draw list (whatever its current vertex base).
struct ReplayCmd {
  ImTextureRef tex;
  ImVec4 clip;
  std::vector<ImDrawVert> verts;  // 3 per triangle
};
std::vector<ReplayCmd> g_snapshot;
int g_snapshotFrame = -1;

void collect(const ImDrawList* dl, int cmd0, int idx0, std::vector<ReplayCmd>& out) {
  out.clear();
  for (int c = cmd0; c < dl->CmdBuffer.Size; ++c) {
    const ImDrawCmd& cmd = dl->CmdBuffer[c];
    if (cmd.UserCallback != nullptr) continue;
    const int i0 = std::max(static_cast<int>(cmd.IdxOffset), idx0);
    const int i1 = static_cast<int>(cmd.IdxOffset + cmd.ElemCount);
    if (i1 <= i0) continue;
    ReplayCmd rc;
    rc.tex = cmd.TexRef;
    rc.clip = cmd.ClipRect;
    rc.verts.resize(static_cast<size_t>(i1 - i0));
    for (int i = i0; i < i1; ++i) rc.verts[static_cast<size_t>(i - i0)] = dl->VtxBuffer[cmd.VtxOffset + dl->IdxBuffer[i]];
    out.push_back(std::move(rc));
  }
}

void replay(ImDrawList* dl, const std::vector<ReplayCmd>& cmds, ImVec2 min, ImVec2 max) {
  const float sx = (max.x - min.x) / std::max(1e-3f, g_rt.srcMax.x - g_rt.srcMin.x);
  const float sy = (max.y - min.y) / std::max(1e-3f, g_rt.srcMax.y - g_rt.srcMin.y);
  auto map = [&](ImVec2 p) { return ImVec2(min.x + (p.x - g_rt.srcMin.x) * sx, min.y + (p.y - g_rt.srcMin.y) * sy); };
  for (const ReplayCmd& rc : cmds) {
    const ImVec2 c0 = map(ImVec2(rc.clip.x, rc.clip.y)), c1 = map(ImVec2(rc.clip.z, rc.clip.w));
    dl->PushClipRect(c0, c1, true);
    dl->PushTexture(rc.tex);
    constexpr size_t kChunk = 3 * 20000;
    for (size_t at = 0; at < rc.verts.size(); at += kChunk) {
      const int n = static_cast<int>(std::min(kChunk, rc.verts.size() - at));
      dl->PrimReserve(n, n);
      const unsigned base = dl->_VtxCurrentIdx;
      for (int i = 0; i < n; ++i) {
        ImDrawVert v = rc.verts[at + static_cast<size_t>(i)];
        v.pos = map(v.pos);
        dl->_VtxWritePtr[i] = v;
        dl->_IdxWritePtr[i] = static_cast<ImDrawIdx>(base + static_cast<unsigned>(i));
      }
      dl->_VtxWritePtr += n;
      dl->_IdxWritePtr += n;
      dl->_VtxCurrentIdx += static_cast<unsigned>(n);
    }
    dl->PopTexture();
    dl->PopClipRect();
  }
}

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

uint64_t sceneFrameCounter() { return g_rt.frameCounter; }
bool sceneDrewThisFrame() {
  return ImGui::GetCurrentContext() != nullptr && g_rt.advancedFrame == ImGui::GetFrameCount();
}
bool sceneActive() { return !g_rt.activeId.empty(); }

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
  const int frameNo = ImGui::GetFrameCount();
  if (g_rt.drawnFrame == frameNo && g_rt.activeId == g->decoration) {
    // Second (third...) call this frame: replay, never advance twice.
    if (g_snapshotFrame != frameNo) {
      collect(g_rt.srcDl, g_rt.srcCmd0, g_rt.srcIdx0, g_snapshot);
      g_snapshotFrame = frameNo;
    }
    replay(dl, g_snapshot, min, max);
    g_rt.replayWantedUntil = frameNo + 120;
    return true;
  }

  const ImGuiIO& io = ImGui::GetIO();
  const bool screenshot = screenshotMode();
  // The screenshot window is hidden and never focused; it always animates.
  const bool paused = !screenshot && (g_rt.userPaused || (io.AppFocusLost && !ignoreFocus()) || sceneHeld());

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

  const int cmd0 = dl->CmdBuffer.Size - 1;
  const int idx0 = dl->IdxBuffer.Size;
  const bool fresh = f.restarted;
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

  // Signal + replay bookkeeping.
  if (dt > 0.0f || fresh) {
    ++g_rt.frameCounter;
    g_rt.advancedFrame = frameNo;
  }
  g_rt.drawnFrame = frameNo;
  g_rt.srcDl = dl;
  g_rt.srcCmd0 = std::max(0, cmd0);
  g_rt.srcIdx0 = idx0;
  g_rt.srcMin = min;
  g_rt.srcMax = max;
  if (g_rt.replayWantedUntil >= frameNo) {
    // Repeats happen every frame: copy now, in case the source list goes away.
    collect(dl, g_rt.srcCmd0, idx0, g_snapshot);
    g_snapshotFrame = frameNo;
  }

  // Up to 60 fps (SHIBA_SCENE_FPS overrides). Per-frame cost is dominated by
  // submitting the whole UI to SDL_Renderer, not by the scene itself (see
  // app/src/render_draw_data.hpp); measure with SHIBA_BENCH_OFFSCREEN=1.
  if (!paused && !screenshot) requestRedrawIn(sceneFrameIntervalMs());
  return true;
}

}  // namespace shiba::ui
