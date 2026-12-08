#include "scene_util.hpp"

#include <imgui_internal.h>
#include <nlohmann/json.hpp>

#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <random>

#include "shiba/ui/app_context.hpp"

namespace shiba::ui::themes_b {

float rnd() {
  static std::mt19937 gen{std::random_device{}()};
  static std::uniform_real_distribution<float> dist(0.0f, 1.0f);
  float v = dist(gen);
  return v >= 1.0f ? 0.99999994f : v;
}

int FixedStep::steps(float dt, int maxSteps) {
  acc += dt;
  constexpr double kStep = 1.0 / 60.0;
  int n = static_cast<int>(acc / kStep);
  acc -= n * kStep;
  if (n > maxSteps) n = maxSteps;
  return n;
}

bool SceneLife::needsBuild(const SceneFrame& f) {
  const ImVec2 sz(f.max.x - f.min.x, f.max.y - f.min.y);
  const bool rebuild = !started || f.restarted || std::fabs(sz.x - size.x) > 0.5f || std::fabs(sz.y - size.y) > 0.5f;
  started = true;
  size = sz;
  return rebuild;
}

bool pointerOverBackground() {
  ImGuiContext* g = ImGui::GetCurrentContext();
  if (g == nullptr) return false;
  if (ImGui::IsAnyItemHovered() || ImGui::IsAnyItemActive()) return false;
  if (ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) return false;
  // The page area is the "##content" window; anything else under the cursor
  // (sidebar, floating widgets, modals, toasts) is interface.
  if (ImGuiWindow* w = g->HoveredWindow) return w == w->RootWindow && std::strcmp(w->Name, "##content") == 0;
  return true;
}

bool mouseReleased() { return ImGui::GetIO().MouseReleased[ImGuiMouseButton_Left]; }

Pointer readPointer(const SceneFrame& f, ImVec2& lastMouse) {
  Pointer p;
  p.valid = f.mouse.x > -9000.0f;
  if (p.valid) p.pos = ImVec2(f.mouse.x - f.min.x, f.mouse.y - f.min.y);
  p.moved = p.valid && (p.pos.x != lastMouse.x || p.pos.y != lastMouse.y);
  lastMouse = p.pos;
  p.down = f.mouseDown && p.valid;
  p.backgroundDown = f.backgroundMouseDown && p.valid;
  p.overBackground = p.valid && !f.paused && pointerOverBackground();
  return p;
}

namespace {

struct Scores {
  std::map<std::string, int> values;
  bool loaded = false;
  bool dirty = false;
  std::chrono::steady_clock::time_point lastWrite{};

  std::filesystem::path file() const {
    const std::string& dir = app().userDataDir;
    if (dir.empty()) return {};
    return std::filesystem::path(dir) / "theme-scores.json";
  }
  void load() {
    if (loaded) return;
    loaded = true;
    const auto path = file();
    if (path.empty()) return;
    std::ifstream in(path);
    if (!in) return;
    try {
      nlohmann::json j = nlohmann::json::parse(in);
      for (auto it = j.begin(); it != j.end(); ++it)
        if (it.value().is_number_integer()) values[it.key()] = it.value().get<int>();
    } catch (...) {
      // A decorative best score isn't worth surfacing a storage failure for.
    }
  }
  void save() {
    const auto path = file();
    dirty = false;
    lastWrite = std::chrono::steady_clock::now();
    if (path.empty()) return;
    try {
      nlohmann::json j = nlohmann::json::object();
      for (const auto& [k, v] : values) j[k] = v;
      std::ofstream out(path, std::ios::trunc);
      out << j.dump();
    } catch (...) {
    }
  }
  ~Scores() {
    if (dirty) save();
  }
};

Scores& scores() {
  static Scores s;
  return s;
}

}  // namespace

int readBest(const char* key) {
  Scores& s = scores();
  s.load();
  auto it = s.values.find(key);
  return it == s.values.end() ? 0 : it->second;
}

void writeBest(const char* key, int value) {
  Scores& s = scores();
  s.load();
  int& v = s.values[key];
  if (v != value) {
    v = value;
    s.dirty = true;
  }
  // The games beat their record every frame while a run is going; write at most
  // every two seconds (and once more at exit).
  if (s.dirty && std::chrono::steady_clock::now() - s.lastWrite > std::chrono::seconds(2)) s.save();
}

std::string padNumber(int n, int width) {
  std::string s = std::to_string(n);
  if (static_cast<int>(s.size()) < width) s.insert(0, static_cast<size_t>(width) - s.size(), '0');
  return s;
}

}  // namespace shiba::ui::themes_b
