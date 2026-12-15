// QA harness: see qa_harness.hpp (script language) and native/scripts/qa/run_qa.py.
#if !defined(SHIBA_RELEASE_IDENTITY)

#include "qa/qa_harness.hpp"

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <nlohmann/json.hpp>

#include "imgui_qa_hooks.h"
#include "qa/qa_hooks.hpp"
#include "shiba/core/database.hpp"
#include "shiba/core/events.hpp"
#include "shiba/core/json_models.hpp"
#include "shiba/core/main_queue.hpp"
#include "shiba/ui/app_context.hpp"
#include "shiba/ui/router.hpp"
#include "shiba/ui/ui.hpp"

namespace qa {
namespace {

namespace core = shiba::core;
namespace ui = shiba::ui;

// ---- State shared with the SDL overrides -------------------------------------------------

bool g_active = false;
int g_urlCount = 0;
std::vector<std::string> g_urls;
int g_dialogCount = 0;
std::deque<std::string> g_dialogReplies;  // "" = cancel
std::string g_clipboard;

// ---- Item registry (filled by the ImGui test-engine hook) --------------------------------

struct Item {
  ImGuiID id = 0;
  ImGuiID seed = 0;  // top of the ID stack when the item was added
  ImGuiID parentSeed = 0;  // the entry below it (for "scope>>label" queries)
  ImRect bb;
  ImRect clip;  // window clip rect at the time
  ImGuiWindow* window = nullptr;
  std::string windowName;
  std::string label;  // from ItemInfo (standard widgets only)
  ImGuiItemFlags itemFlags = 0;
  ImGuiItemStatusFlags status = 0;
};

ImGuiContext* g_ctx = nullptr;
std::vector<Item> g_items;
std::unordered_map<ImGuiID, size_t> g_lastIndex;  // id -> index of its last add this frame

void onItemAdd(ImGuiContext* ctx, ImGuiID id, const ImRect& bb, const ImGuiLastItemData* data) {
  if (ctx != g_ctx || data == nullptr) return;  // NULL: window registrations
  ImGuiWindow* w = ctx->CurrentWindow;
  // ImGui's implicit fallback window (NewFrame always opens it) is not app UI.
  if (w == nullptr || std::strcmp(w->Name, "Debug##Default") == 0) return;
  Item it;
  it.id = id;
  it.seed = w->IDStack.empty() ? w->ID : w->IDStack.back();
  it.parentSeed = w->IDStack.Size >= 2 ? w->IDStack[w->IDStack.Size - 2] : 0;
  it.bb = bb;
  it.clip = w->ClipRect;
  it.window = w;
  it.windowName = w->Name ? w->Name : "";
  it.itemFlags = data->ItemFlags;
  it.status = data->StatusFlags;
  g_lastIndex[id] = g_items.size();
  g_items.push_back(std::move(it));
}

void onItemInfo(ImGuiContext* ctx, ImGuiID id, const char* label, ImGuiItemStatusFlags flags) {
  if (ctx != g_ctx) return;
  auto f = g_lastIndex.find(id);
  if (f == g_lastIndex.end()) return;
  Item& it = g_items[f->second];
  if (label) it.label = label;
  it.status |= flags;
}

// ---- Script -----------------------------------------------------------------------------

struct Line {
  int number = 0;
  std::vector<std::string> args;  // quotes removed
  std::string raw;
};

std::vector<std::string> tokenize(const std::string& s) {
  std::vector<std::string> out;
  size_t i = 0;
  while (i < s.size()) {
    while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
    if (i >= s.size()) break;
    // Comment: '#' at the start of the line or followed by a space ("##id" stays a token).
    if (s[i] == '#' && (out.empty() || i + 1 >= s.size() || s[i + 1] == ' ')) break;
    std::string tok;
    if (s[i] == '"') {
      ++i;
      while (i < s.size() && s[i] != '"') {
        if (s[i] == '\\' && i + 1 < s.size()) {
          ++i;
          tok += s[i] == 'n' ? '\n' : s[i];
        } else {
          tok += s[i];
        }
        ++i;
      }
      ++i;
      out.push_back(tok);
      out.back().insert(0, 1, '\x01');  // marks a quoted token (kept verbatim)
      continue;
    }
    while (i < s.size() && !std::isspace(static_cast<unsigned char>(s[i]))) tok += s[i++];
    out.push_back(tok);
  }
  for (auto& t : out)
    if (!t.empty() && t[0] == '\x01') t.erase(0, 1);
  return out;
}

struct Failure {
  std::string message;
};

struct TestResult {
  std::string name;
  bool failed = false;
  std::string message;
  int line = 0;
};

class Runner {
 public:
  Runner(SDL_Window* w, SDL_Renderer* r, const Callbacks& cb, std::string outDir)
      : window_(w), renderer_(r), cb_(cb), outDir_(std::move(outDir)) {
    vars_["out"] = outDir_;  // ${out}: the QA output folder
  }

  int run(const std::string& path);

 private:
  [[maybe_unused]] SDL_Window* window_;
  SDL_Renderer* renderer_;
  Callbacks cb_;
  std::string outDir_;
  std::string scriptName_;
  std::deque<TestResult> results_;  // deque: `cur` stays valid across push_back
  std::map<std::string, std::string> vars_;
  bool forceFontDensity_ = false;
  std::vector<std::string> toasts_;
  size_t toastMark_ = 0;
  ImVec2 mouse_{-FLT_MAX, -FLT_MAX};
  int frame_ = 0;
  std::vector<std::string> dict_;
  bool dictLoaded_ = false;

  // ---- frames ----
  void frame() {
    g_items.clear();
    g_lastIndex.clear();
    SDL_PumpEvents();
    // "fontdensity on": experiment for the crispness report - every font rasterises
    // at the framebuffer density, not only the one ImGui::PushFont last set.
    if (forceFontDensity_)
      for (ImFont* f : io().Fonts->Fonts) f->CurrentRasterizerDensity = io().DisplayFramebufferScale.x;
    cb_.renderFrame(renderer_, true);
    ui::endFrame();
    ++frame_;
  }
  void frames(int n) {
    for (int i = 0; i < n; ++i) frame();
  }

  // ---- item queries ----
  static bool parseHexId(const std::string& q, ImGuiID* out) {
    if (q.size() > 3 && q[0] == '#' && q[1] == '0' && (q[2] == 'x' || q[2] == 'X')) {
      *out = static_cast<ImGuiID>(std::strtoul(q.c_str() + 3, nullptr, 16));
      return true;
    }
    return false;
  }
  // One ID-stack component: "int:N" hashes like PushID(int), anything else like PushID(str).
  static ImGuiID hashPart(const std::string& part, ImGuiID seed) {
    if (part.rfind("int:", 0) == 0) {
      const int n = std::atoi(part.c_str() + 4);
      return ImHashData(&n, sizeof(int), seed);
    }
    return ImHashStr(part.c_str(), 0, seed);
  }
  static bool matches(const Item& it, const std::string& q) {
    ImGuiID hex = 0;
    if (parseHexId(q, &hex)) return it.id == hex;
    // "scope>>label": label hashed in a PushID(scope) directly inside the item's parent scope.
    if (const size_t sep = q.find(">>"); sep != std::string::npos) {
      const std::string scope = q.substr(0, sep), label = q.substr(sep + 2);
      return hashPart(scope, it.parentSeed) == it.seed && hashPart(label, it.seed) == it.id;
    }
    if (q.rfind("int:", 0) == 0) {
      const int n = std::atoi(q.c_str() + 4);
      return ImHashData(&n, sizeof(int), it.seed) == it.id;
    }
    if (ImHashStr(q.c_str(), 0, it.seed) == it.id) return true;
    if (!it.label.empty()) {
      if (it.label == q) return true;
      const size_t p = it.label.find("##");
      if (p != std::string::npos && it.label.substr(0, p) == q) return true;
      // "##suffix" also matches "Visible label##suffix".
      if (q.size() > 2 && q[0] == '#' && q[1] == '#' && p != std::string::npos && it.label.substr(p) == q) return true;
    }
    return false;
  }
  std::vector<const Item*> find(const std::string& q, const std::string& inWindow) const {
    std::vector<const Item*> out;
    std::unordered_set<ImGuiID> seen;
    for (const Item& it : g_items) {
      if (!inWindow.empty() && it.windowName.find(inWindow) == std::string::npos) continue;
      if (!matches(it, q)) continue;
      if (!seen.insert(it.id).second) continue;  // the same item added twice in one frame
      out.push_back(&it);
    }
    return out;
  }
  static bool visible(const Item& it) {
    ImRect r = it.bb;
    r.ClipWithFull(it.clip);
    return r.GetWidth() > 0.5f && r.GetHeight() > 0.5f;
  }

  // ---- input ----
  ImGuiIO& io() { return ImGui::GetIO(); }
  void moveTo(ImVec2 p, int settle = 1) {
    mouse_ = p;
    io().AddMousePosEvent(p.x, p.y);
    frames(settle);
  }
  void button(int b, bool down) {
    io().AddMouseButtonEvent(b, down);
    frame();
  }
  void clickAt(ImVec2 p, int b = 0, int count = 1) {
    moveTo(p, 2);
    for (int i = 0; i < count; ++i) {
      button(b, true);
      button(b, false);
    }
    frames(4);  // past the double-click window (0.3s at 0.1s per frame) and animations
  }

  struct Target {
    const Item* item = nullptr;
    ImVec2 point;
  };

  // Finds the item (scrolling its window when it is out of view) and the point to press.
  Target locate(const std::string& q, const std::string& inWindow, int index, const std::string& atX, const std::string& atY) {
    for (int attempt = 0; attempt < 12; ++attempt) {
      auto found = find(q, inWindow);
      if (index < 0) index = static_cast<int>(found.size()) + index;  // -1 = last match
      if (index < 0 || static_cast<int>(found.size()) <= index) {
        index = index < 0 ? -1 : index;
        if (attempt < 2) {
          frame();
          continue;
        }
        throw Failure{"item not found: \"" + q + "\"" + (inWindow.empty() ? "" : " in \"" + inWindow + "\"") +
                      (found.empty() ? "" : " (only " + std::to_string(found.size()) + " match)")};
      }
      const Item* it = found[static_cast<size_t>(index)];
      ImVec2 p = it->bb.GetCenter();
      auto coord = [](const std::string& s, float lo, float hi) -> std::optional<float> {
        if (s.empty() || s == "c") return std::nullopt;
        const float v = std::strtof(s.c_str(), nullptr);
        return v < 0 || s[0] == '-' ? hi + v : lo + v;
      };
      if (auto x = coord(atX, it->bb.Min.x, it->bb.Max.x)) p.x = *x;
      if (auto y = coord(atY, it->bb.Min.y, it->bb.Max.y)) p.y = *y;
      ImRect vis = it->bb;
      vis.ClipWithFull(it->clip);
      if (vis.Contains(p) || (atX.empty() && atY.empty() && visible(*it) && vis.GetHeight() >= std::min(8.0f, it->bb.GetHeight()))) {
        if (!vis.Contains(p)) p = vis.GetCenter();
        return Target{it, p};
      }
      // Scroll the nearest scrollable ancestor so the point comes into view.
      ImGuiWindow* w = it->window;
      while (w && w->ScrollMax.y <= 0.0f && (w->Flags & ImGuiWindowFlags_ChildWindow)) w = w->ParentWindow;
      if (w == nullptr || w->ScrollMax.y <= 0.0f) throw Failure{"item \"" + q + "\" is clipped and its window cannot scroll"};
      const float dy = p.y - (it->clip.Min.y + it->clip.Max.y) * 0.5f;
      ImGui::SetScrollY(w, std::clamp(w->Scroll.y + dy, 0.0f, w->ScrollMax.y));
      frames(2);
    }
    throw Failure{"item \"" + q + "\" could not be scrolled into view"};
  }

  // ---- keys ----
  static ImGuiKey keyFromName(std::string n) {
    std::string l;
    for (char c : n) l += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    static const std::map<std::string, ImGuiKey> k = {
        {"enter", ImGuiKey_Enter},       {"return", ImGuiKey_Enter},   {"escape", ImGuiKey_Escape},  {"esc", ImGuiKey_Escape},
        {"tab", ImGuiKey_Tab},           {"backspace", ImGuiKey_Backspace}, {"delete", ImGuiKey_Delete}, {"up", ImGuiKey_UpArrow},
        {"down", ImGuiKey_DownArrow},    {"left", ImGuiKey_LeftArrow}, {"right", ImGuiKey_RightArrow}, {"home", ImGuiKey_Home},
        {"end", ImGuiKey_End},           {"space", ImGuiKey_Space},    {"pageup", ImGuiKey_PageUp},  {"pagedown", ImGuiKey_PageDown},
        {"keypadenter", ImGuiKey_KeypadEnter}};
    if (auto f = k.find(l); f != k.end()) return f->second;
    if (l.size() == 1 && l[0] >= 'a' && l[0] <= 'z') return static_cast<ImGuiKey>(ImGuiKey_A + (l[0] - 'a'));
    if (l.size() == 1 && l[0] >= '0' && l[0] <= '9') return static_cast<ImGuiKey>(ImGuiKey_0 + (l[0] - '0'));
    if (l.size() >= 2 && l[0] == 'f') {
      const int fn = std::atoi(l.c_str() + 1);
      if (fn >= 1 && fn <= 12) return static_cast<ImGuiKey>(ImGuiKey_F1 + fn - 1);
    }
    return ImGuiKey_None;
  }
  void pressKey(const std::string& combo) {
    std::vector<ImGuiKey> mods;
    ImGuiKey key = ImGuiKey_None;
    std::stringstream ss(combo);
    std::string part;
    while (std::getline(ss, part, '+')) {
      std::string l;
      for (char c : part) l += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
      // What the SDL backend sends for the physical key (ImGui swaps Cmd/Ctrl on macOS itself).
      if (l == "ctrl") mods.push_back(ImGuiMod_Ctrl);
      else if (l == "cmd" || l == "super") mods.push_back(ImGuiMod_Super);
      else if (l == "shift") mods.push_back(ImGuiMod_Shift);
      else if (l == "alt" || l == "option") mods.push_back(ImGuiMod_Alt);
      else key = keyFromName(part);
    }
    if (key == ImGuiKey_None) throw Failure{"unknown key: " + combo};
    for (ImGuiKey m : mods) io().AddKeyEvent(m, true);
    if (!mods.empty()) frame();
    io().AddKeyEvent(key, true);
    frame();
    io().AddKeyEvent(key, false);
    for (ImGuiKey m : mods) io().AddKeyEvent(m, false);
    frames(3);
  }

  // ---- values ----
  std::string expand(const std::string& in) {
    // ${var} anywhere in a token; a whole token $var, $var+N, $var-N; or a literal.
    std::string e;
    for (size_t i = 0; i < in.size(); ++i) {
      if (in[i] == '$' && i + 1 < in.size() && in[i + 1] == '{') {
        const size_t end = in.find('}', i);
        if (end == std::string::npos) throw Failure{"unterminated ${ in " + in};
        auto f = vars_.find(in.substr(i + 2, end - i - 2));
        if (f == vars_.end()) throw Failure{"unknown variable " + in.substr(i, end - i + 1)};
        e += f->second;
        i = end;
      } else {
        e += in[i];
      }
    }
    if (e.empty() || e[0] != '$') return e;
    size_t p = 1;
    while (p < e.size() && (std::isalnum(static_cast<unsigned char>(e[p])) || e[p] == '_')) ++p;
    const std::string name = e.substr(1, p - 1);
    auto f = vars_.find(name);
    if (f == vars_.end()) throw Failure{"unknown variable $" + name};
    if (p >= e.size()) return f->second;
    const double base = std::strtod(f->second.c_str(), nullptr);
    const double delta = std::strtod(e.c_str() + p, nullptr);  // "+1" / "-2"
    const double v = base + delta;
    char buf[64];
    std::snprintf(buf, sizeof buf, "%g", v);
    return buf;
  }
  static bool isNumber(const std::string& s, double* out) {
    if (s.empty()) return false;
    char* end = nullptr;
    const double v = std::strtod(s.c_str(), &end);
    if (end == s.c_str() || *end != '\0') return false;
    *out = v;
    return true;
  }
  static bool compare(const std::string& a, const std::string& op, const std::string& b) {
    double x = 0, y = 0;
    if (isNumber(a, &x) && isNumber(b, &y)) {
      if (op == "==") return x == y;
      if (op == "!=") return x != y;
      if (op == ">=") return x >= y;
      if (op == "<=") return x <= y;
      if (op == ">") return x > y;
      if (op == "<") return x < y;
    }
    if (op == "==") return a == b;
    if (op == "!=") return a != b;
    if (op == "~") return a.find(b) != std::string::npos;
    if (op == "!~") return a.find(b) == std::string::npos;
    throw Failure{"bad comparison " + a + " " + op + " " + b};
  }
  std::string sql(const std::string& q) {
    auto db = ui::app().db();
    if (!db) throw Failure{"no database"};
    auto lk = db->lock();
    try {
      core::Statement st = db->prepare(q);
      if (!st.step()) return "";
      return st.isNull(0) ? "null" : st.str(0);
    } catch (const std::exception& e) {
      throw Failure{std::string("sql error: ") + e.what()};
    }
  }
  std::string setting(const std::string& key) {
    nlohmann::json j = ui::app().settings();
    if (!j.contains(key)) throw Failure{"no setting " + key};
    const auto& v = j[key];
    if (v.is_string()) return v.get<std::string>();
    if (v.is_boolean()) return v.get<bool>() ? "true" : "false";
    return v.dump();
  }
  bool windowActive(const std::string& sub) const {
    for (ImGuiWindow* w : g_ctx->Windows)
      if (w->Active && !w->Hidden && std::string(w->Name).find(sub) != std::string::npos) return true;
    return false;
  }
  std::string activeWindows() const {
    std::string s;
    for (ImGuiWindow* w : g_ctx->Windows)
      if (w->Active && !w->Hidden && !(w->Flags & ImGuiWindowFlags_ChildWindow)) s += std::string(s.empty() ? "" : ", ") + w->Name;
    return s;
  }

  // ---- dump ----
  void loadDict() {
    if (dictLoaded_) return;
    dictLoaded_ = true;
    const char* p = std::getenv("SHIBA_QA_DICT");
    if (!p || !*p) return;
    std::ifstream f(p);
    std::string line;
    while (std::getline(f, line))
      if (!line.empty()) dict_.push_back(line);
  }
  void dump(const std::string& filter) {
    loadDict();
    std::unordered_map<ImGuiID, std::unordered_map<ImGuiID, const std::string*>> bySeed;
    auto resolve = [&](const Item& it) -> std::string {
      if (!it.label.empty()) return it.label;
      auto& m = bySeed[it.seed];
      if (m.empty())
        for (const std::string& s : dict_) m.emplace(ImHashStr(s.c_str(), 0, it.seed), &s);
      for (int n = 0; n < 64; ++n)
        if (ImHashData(&n, sizeof(int), it.seed) == it.id) return "int:" + std::to_string(n);
      auto f = m.find(it.id);
      return f != m.end() ? *f->second : std::string("?");
    };
    std::printf("[qa] ---- dump (frame %d) ----\n", frame_);
    std::unordered_set<ImGuiID> seen;
    for (const Item& it : g_items) {
      if (!seen.insert(it.id).second) continue;
      const std::string name = resolve(it);
      if (!filter.empty() && name.find(filter) == std::string::npos && it.windowName.find(filter) == std::string::npos) continue;
      std::printf("[qa]   #0x%08X  %-38s  win=%-36.36s  rect=(%.0f,%.0f %.0fx%.0f)%s%s\n", it.id, ("\"" + name + "\"").c_str(),
                  it.windowName.c_str(), it.bb.Min.x, it.bb.Min.y, it.bb.GetWidth(), it.bb.GetHeight(), visible(it) ? "" : " [clipped]",
                  (it.itemFlags & ImGuiItemFlags_Disabled) ? " [disabled]" : "");
    }
    std::printf("[qa]   windows: %s\n", activeWindows().c_str());
    std::fflush(stdout);
  }

  // ---- pixels ----
  bool readPixels(std::vector<unsigned char>* px, int* w, int* h) {
    SDL_Surface* shot = SDL_RenderReadPixels(renderer_, nullptr);
    if (!shot) return false;
    SDL_Surface* rgba = SDL_ConvertSurface(shot, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(shot);
    if (!rgba) return false;
    *w = rgba->w;
    *h = rgba->h;
    px->resize(static_cast<size_t>(rgba->w) * rgba->h * 4);
    for (int y = 0; y < rgba->h; ++y)
      std::copy_n(static_cast<unsigned char*>(rgba->pixels) + static_cast<size_t>(y) * rgba->pitch, static_cast<size_t>(rgba->w) * 4,
                  px->data() + static_cast<size_t>(y) * rgba->w * 4);
    SDL_DestroySurface(rgba);
    for (size_t i = 3; i < px->size(); i += 4) (*px)[i] = 255;
    return true;
  }
  // Crop (in points) upscaled with nearest-neighbour, for looking at text edges.
  void zoom(float x, float y, float w, float h, int factor, const std::string& name) {
    std::vector<unsigned char> px;
    int pw = 0, ph = 0;
    if (!readPixels(&px, &pw, &ph)) throw Failure{"read pixels failed"};
    const float s = io().DisplayFramebufferScale.x;
    const int x0 = std::clamp(static_cast<int>(x * s), 0, pw - 1), y0 = std::clamp(static_cast<int>(y * s), 0, ph - 1);
    const int cw = std::clamp(static_cast<int>(w * s), 1, pw - x0), ch = std::clamp(static_cast<int>(h * s), 1, ph - y0);
    std::vector<unsigned char> out(static_cast<size_t>(cw) * factor * ch * factor * 4);
    for (int yy = 0; yy < ch * factor; ++yy)
      for (int xx = 0; xx < cw * factor; ++xx) {
        const unsigned char* src = &px[(static_cast<size_t>(y0 + yy / factor) * pw + (x0 + xx / factor)) * 4];
        std::copy_n(src, 4, &out[(static_cast<size_t>(yy) * cw * factor + xx) * 4]);
      }
    ui::writePng(outPath(name), cw * factor, ch * factor, out.data());
  }
  std::string outPath(const std::string& name) const {
    std::filesystem::path p(name);
    if (p.is_absolute()) return name;
    return (std::filesystem::path(outDir_) / (scriptName_ + "__" + name)).string();
  }

  // Text crispness: every glyph quad of the last frame should start on a whole
  // device pixel, and every baked font size should be rasterised at the
  // framebuffer density.
  void checkGlyphs(TestResult& t, const std::string& limitStr) {
    ImDrawData* dd = ImGui::GetDrawData();
    ImFontAtlas* atlas = io().Fonts;
    const float s = io().DisplayFramebufferScale.x;
    const ImVec2 white = atlas->TexUvWhitePixel;
    int quads = 0, offPixel = 0, reported = 0, upscaled = 0;
    const int limit = limitStr.empty() ? 8 : std::atoi(limitStr.c_str());
    std::map<std::string, int> offByWindow;
    for (ImDrawList* dl : dd->CmdLists) {
      for (const ImDrawCmd& cmd : dl->CmdBuffer) {
        if (cmd.UserCallback || cmd.ElemCount == 0) continue;
        if (cmd.GetTexID() != atlas->TexRef.GetTexID()) continue;
        const ImDrawIdx* idx = dl->IdxBuffer.Data + cmd.IdxOffset;
        for (unsigned int e = 0; e + 5 < cmd.ElemCount; e += 6) {
          // PrimRectUV: indices a,b,c a,c,d; vertex a = top-left.
          const ImDrawVert& a = dl->VtxBuffer[cmd.VtxOffset + idx[e]];
          const ImDrawVert& c = dl->VtxBuffer[cmd.VtxOffset + idx[e + 2]];
          if (a.uv.x == white.x && a.uv.y == white.y) continue;
          if (a.uv.x == c.uv.x || a.uv.y == c.uv.y) continue;  // not a textured quad
          if (a.pos.y != dl->VtxBuffer[cmd.VtxOffset + idx[e + 1]].pos.y) continue;  // not axis aligned rect
          if (c.uv.x < a.uv.x || c.uv.y < a.uv.y) continue;  // mirrored: an atlas shape, not a glyph
          ++quads;
          // Texels per device pixel: 1 for glyphs baked at the framebuffer density,
          // 0.5 for 1x bakes stretched over a Retina framebuffer (soft text).
          const float texW = static_cast<float>(atlas->TexData ? atlas->TexData->Width : 0);
          const float quadPx = (c.pos.x - a.pos.x) * s;
          if (texW > 0 && quadPx > 1.0f) {
            const float ratio = (c.uv.x - a.uv.x) * texW / quadPx;
            if (ratio < 0.8f && upscaled++ < limit)
              std::printf("[qa]   glyph from a low-density bake at (%.1f,%.1f)pt %.1fx%.1fpt ratio %.2f in %s\n", a.pos.x, a.pos.y,
                          c.pos.x - a.pos.x, c.pos.y - a.pos.y, ratio, dl->_OwnerName ? dl->_OwnerName : "?");
          }
          const float fx = a.pos.x * s - std::round(a.pos.x * s), fy = a.pos.y * s - std::round(a.pos.y * s);
          if (std::fabs(fx) > 0.02f || std::fabs(fy) > 0.02f) {
            ++offPixel;
            const std::string owner = dl->_OwnerName ? dl->_OwnerName : "?";
            ++offByWindow[owner];
            if (reported++ < limit)
              std::printf("[qa]   glyph off-pixel at (%.2f,%.2f)pt frac=(%.2f,%.2f)px in %s\n", a.pos.x, a.pos.y, fx, fy, owner.c_str());
          }
        }
      }
    }
    std::string densities;
    int badDensity = 0;
    for (ImFont* f : atlas->Fonts) {
      ImFontAtlasBuilder* b = atlas->Builder;
      (void)b;
      for (int i = 0; i < atlas->Builder->BakedPool.Size; ++i) {
        ImFontBaked* baked = &atlas->Builder->BakedPool[i];
        if (baked->OwnerFont != f || baked->LastUsedFrame < atlas->Builder->FrameCount - 2) continue;
        if (std::fabs(baked->RasterizerDensity - s) > 0.01f) {
          ++badDensity;
          char buf[96];
          std::snprintf(buf, sizeof buf, " %.1fpx@d%.2f", baked->Size, baked->RasterizerDensity);
          densities += buf;
        }
      }
    }
    std::printf("[qa]   glyphs: %d quads, %d off whole device pixels, %d drawn from bakes below device density (scale %.2f); "
                "baked sizes in use at another density (incl. measurement-only): %d%s\n",
                quads, offPixel, upscaled, s, badDensity, densities.c_str());
    for (auto& [wname, n] : offByWindow) std::printf("[qa]     %5d off-pixel glyphs in %s\n", n, wname.c_str());
    std::fflush(stdout);
    if (upscaled > 0) throw Failure{std::to_string(upscaled) + " glyph quads drawn from bakes below framebuffer density " + std::to_string(s)};
    if (offPixel > 0) throw Failure{std::to_string(offPixel) + " of " + std::to_string(quads) + " glyph quads off whole device pixels"};
  }

  void exec(const Line& L, TestResult& t);
};

void Runner::exec(const Line& L, TestResult& t) {
  const auto& a = L.args;
  const std::string& cmd = a[0];
  auto arg = [&](size_t i) -> std::string {
    if (i >= a.size()) throw Failure{"missing argument " + std::to_string(i) + " for " + cmd};
    return expand(a[i]);
  };
  auto opt = [&](const std::string& key) -> std::string {  // `key value` pairs after the main args
    for (size_t i = 1; i + 1 < a.size(); ++i)
      if (a[i] == key) return expand(a[i + 1]);
    return "";
  };
  auto has = [&](const std::string& key) {
    for (size_t i = 1; i < a.size(); ++i)
      if (a[i] == key) return true;
    return false;
  };

  if (cmd == "route" || cmd == "goto") {
    ui::navigate(arg(1));
    frames(4);
  } else if (cmd == "wait") {
    frames(a.size() > 1 ? std::max(1, std::atoi(arg(1).c_str())) : 1);
  } else if (cmd == "waitms") {
    // Real time passes (timers that read the wall clock); frames keep rendering.
    const int ms = std::atoi(arg(1).c_str());
    const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
    while (std::chrono::steady_clock::now() < until) {
      frame();
      SDL_Delay(50);
    }
  } else if (cmd == "click" || cmd == "rclick" || cmd == "dclick" || cmd == "hover") {
    const std::string idx = opt("index");
    std::string atX, atY;
    for (size_t i = 1; i + 2 < a.size(); ++i)
      if (a[i] == "at") atX = expand(a[i + 1]), atY = expand(a[i + 2]);
    if (has("optional") && find(arg(1), opt("in")).empty()) {
      frames(2);
      if (find(arg(1), opt("in")).empty()) {
        std::printf("[qa]   (optional \"%s\" not present)\n", arg(1).c_str());
        return;
      }
    }
    Target tg = locate(arg(1), opt("in"), idx.empty() ? 0 : std::atoi(idx.c_str()), atX, atY);
    if (tg.item->itemFlags & ImGuiItemFlags_Disabled) {
      if (!has("force")) throw Failure{"item \"" + arg(1) + "\" is disabled"};
    }
    if (cmd == "hover") moveTo(tg.point, 3);
    else clickAt(tg.point, cmd == "rclick" ? 1 : 0, cmd == "dclick" ? 2 : 1);
  } else if (cmd == "clickat" || cmd == "rclickat" || cmd == "moveto") {
    const ImVec2 p(std::strtof(arg(1).c_str(), nullptr), std::strtof(arg(2).c_str(), nullptr));
    if (cmd == "moveto") moveTo(p, 2);
    else clickAt(p, cmd == "rclickat" ? 1 : 0);
  } else if (cmd == "press" || cmd == "release") {
    // Low-level: press/release at the current mouse position.
    button(a.size() > 1 ? std::atoi(arg(1).c_str()) : 0, cmd == "press");
  } else if (cmd == "drag") {
    // drag "<id>" dx dy [in ...]: press on the item, move in 8 steps, release.
    Target tg = locate(arg(1), opt("in"), 0, "", "");
    const float dx = std::strtof(arg(2).c_str(), nullptr), dy = std::strtof(arg(3).c_str(), nullptr);
    moveTo(tg.point, 2);
    button(0, true);
    for (int i = 1; i <= 8; ++i) moveTo(ImVec2(tg.point.x + dx * i / 8.0f, tg.point.y + dy * i / 8.0f), 1);
    frames(2);
    button(0, false);
    frames(4);
  } else if (cmd == "dragat") {
    const ImVec2 p(std::strtof(arg(1).c_str(), nullptr), std::strtof(arg(2).c_str(), nullptr));
    const float dx = std::strtof(arg(3).c_str(), nullptr), dy = std::strtof(arg(4).c_str(), nullptr);
    moveTo(p, 2);
    button(0, true);
    for (int i = 1; i <= 8; ++i) moveTo(ImVec2(p.x + dx * i / 8.0f, p.y + dy * i / 8.0f), 1);
    frames(2);
    button(0, false);
    frames(4);
  } else if (cmd == "wheel") {
    // wheel <dy> [at x y]
    if (has("at")) {
      for (size_t i = 1; i + 2 < a.size(); ++i)
        if (a[i] == "at") moveTo(ImVec2(std::strtof(expand(a[i + 1]).c_str(), nullptr), std::strtof(expand(a[i + 2]).c_str(), nullptr)), 1);
    }
    io().AddMouseWheelEvent(0.0f, std::strtof(arg(1).c_str(), nullptr));
    frames(4);
  } else if (cmd == "type") {
    io().AddInputCharactersUTF8(arg(1).c_str());
    frames(2);
  } else if (cmd == "key") {
    pressKey(arg(1));
  } else if (cmd == "selectall") {
    pressKey("cmd+a");
  } else if (cmd == "screenshot") {
    frames(1);
    if (!cb_.writeScreenshot(renderer_, outPath(arg(1)))) throw Failure{"screenshot failed"};
    std::printf("[qa]   screenshot %s\n", outPath(arg(1)).c_str());
  } else if (cmd == "zoom") {
    zoom(std::strtof(arg(1).c_str(), nullptr), std::strtof(arg(2).c_str(), nullptr), std::strtof(arg(3).c_str(), nullptr),
         std::strtof(arg(4).c_str(), nullptr), std::atoi(arg(5).c_str()), arg(6));
  } else if (cmd == "dump") {
    dump(a.size() > 1 ? arg(1) : "");
  } else if (cmd == "log") {
    std::printf("[qa]   %s\n", arg(1).c_str());
  } else if (cmd == "let") {
    // let <name> sql "<query>" | setting <key> | toasts | urls | dialogs | route
    const std::string what = arg(2);
    std::string v;
    if (what == "sql") v = sql(arg(3));
    else if (what == "setting") v = setting(arg(3));
    else if (what == "toasts") v = std::to_string(toasts_.size());
    else if (what == "urls") v = std::to_string(g_urlCount);
    else if (what == "dialogs") v = std::to_string(g_dialogCount);
    else if (what == "route") v = ui::currentRoute().path;
    else if (what == "count") v = std::to_string(find(arg(3), a.size() > 5 && a[4] == "in" ? expand(a[5]) : "").size());
    else if (what == "pixhash") {
      // Hash of the rendered frame inside a rect (points): "did the view change?"
      frames(1);
      std::vector<unsigned char> px;
      int pw = 0, ph = 0;
      if (!readPixels(&px, &pw, &ph)) throw Failure{"read pixels failed"};
      const float sc = io().DisplayFramebufferScale.x;
      int x0 = 0, y0 = 0, x1 = pw, y1 = ph;
      if (a.size() >= 7) {
        x0 = std::clamp(static_cast<int>(std::strtof(arg(3).c_str(), nullptr) * sc), 0, pw);
        y0 = std::clamp(static_cast<int>(std::strtof(arg(4).c_str(), nullptr) * sc), 0, ph);
        x1 = std::clamp(x0 + static_cast<int>(std::strtof(arg(5).c_str(), nullptr) * sc), 0, pw);
        y1 = std::clamp(y0 + static_cast<int>(std::strtof(arg(6).c_str(), nullptr) * sc), 0, ph);
      }
      uint64_t hsh = 1469598103934665603ull;
      for (int yy = y0; yy < y1; ++yy)
        for (int xx = x0; xx < x1; ++xx)
          for (int c = 0; c < 3; ++c) hsh = (hsh ^ px[(static_cast<size_t>(yy) * pw + xx) * 4 + c]) * 1099511628211ull;
      char buf[32];
      std::snprintf(buf, sizeof buf, "h%016llx", static_cast<unsigned long long>(hsh));
      v = buf;
    }
    else throw Failure{"let: unknown source " + what};
    vars_[a[1]] = v;
    std::printf("[qa]   $%s = %s\n", a[1].c_str(), v.c_str());
  } else if (cmd == "dialogreply") {
    // Queues the answer of the next file dialog: a path, or "cancel".
    const std::string v = arg(1);
    g_dialogReplies.push_back(v == "cancel" ? std::string() : v);
  } else if (cmd == "publish") {
    // publish <topic> [json]: post on the core event bus (e.g. trigger toasts).
    // The payload is the rest of the raw line (JSON keeps its quotes and spaces).
    std::string rest = L.raw.substr(L.raw.find("publish") + 7);
    rest.erase(0, rest.find_first_not_of(" \t"));
    const size_t sp = rest.find_first_of(" \t");
    const std::string payload = sp == std::string::npos ? std::string() : rest.substr(sp + 1);
    nlohmann::json j = payload.empty() ? nlohmann::json() : nlohmann::json::parse(payload, nullptr, false);
    if (j.is_discarded()) throw Failure{"publish: payload is not JSON"};
    core::EventBus::instance().publish(arg(1), j);
    frames(4);
  } else if (cmd == "rmfile") {
    // rmfile <name>: delete a file in the QA output folder (nothing outside it).
    const std::string name = arg(1);
    if (name.find('/') != std::string::npos || name.find("..") != std::string::npos) throw Failure{"rmfile takes a bare name"};
    std::error_code ec;
    std::filesystem::remove(std::filesystem::path(outDir_) / name, ec);
  } else if (cmd == "fontdensity") {
    forceFontDensity_ = arg(1) == "on";
    frames(2);
  } else if (cmd == "marktoasts") {
    toastMark_ = toasts_.size();
  } else if (cmd == "checkglyphs") {
    frames(1);
    checkGlyphs(t, a.size() > 1 ? arg(1) : "");
  } else if (cmd == "assert") {
    const std::string kind = arg(1);
    auto fail = [&](const std::string& m) { throw Failure{"assert " + kind + ": " + m}; };
    if (kind == "route") {
      const std::string& r = ui::currentRoute().path;
      if (r != arg(2)) fail("route is " + r + ", expected " + arg(2));
    } else if (kind == "routeprefix") {
      const std::string& r = ui::currentRoute().path;
      if (r.rfind(arg(2), 0) != 0) fail("route is " + r + ", expected prefix " + arg(2));
    } else if (kind == "item" || kind == "noitem" || kind == "enabled" || kind == "disabled") {
      auto found = find(arg(2), opt("in"));
      bool anyVisible = false, anyDisabled = false;
      for (auto* it : found) {
        anyVisible |= visible(*it);
        anyDisabled |= (it->itemFlags & ImGuiItemFlags_Disabled) != 0;
      }
      if (kind == "item" && found.empty()) fail("\"" + arg(2) + "\" not found");
      if (kind == "noitem" && !found.empty() && anyVisible) fail("\"" + arg(2) + "\" is present");
      if (kind == "disabled" && (found.empty() || !anyDisabled)) fail("\"" + arg(2) + "\" not disabled");
      if (kind == "enabled" && (found.empty() || anyDisabled)) fail("\"" + arg(2) + "\" not enabled");
      const std::string cnt = opt("count");
      if (!cnt.empty() && static_cast<int>(found.size()) != std::atoi(cnt.c_str()))
        fail("\"" + arg(2) + "\" count " + std::to_string(found.size()) + ", expected " + cnt);
    } else if (kind == "count") {
      // assert count "<id>" <op> <n> [in <window>]
      auto found = find(arg(2), opt("in"));
      if (!compare(std::to_string(found.size()), arg(3), arg(4))) fail(std::to_string(found.size()) + " " + arg(3) + " " + arg(4));
    } else if (kind == "window" || kind == "nowindow") {
      const bool on = windowActive(arg(2));
      if (kind == "window" && !on) fail("no active window \"" + arg(2) + "\" (active: " + activeWindows() + ")");
      if (kind == "nowindow" && on) fail("window \"" + arg(2) + "\" is active");
    } else if (kind == "modal" || kind == "nomodal") {
      const std::string sub = std::string("##modal_") + (a.size() > 2 ? arg(2) : "");
      const bool on = windowActive(sub);
      if (kind == "modal" && !on) fail("no modal \"" + sub + "\" (active: " + activeWindows() + ")");
      if (kind == "nomodal" && on) fail("modal \"" + sub + "\" is open");
    } else if (kind == "file" || kind == "nofile") {
      // assert file <path> [minBytes]
      std::error_code ec;
      const bool exists = std::filesystem::is_regular_file(arg(2), ec);
      if (kind == "nofile" && exists) fail("file exists: " + arg(2));
      if (kind == "file") {
        if (!exists) fail("no file " + arg(2));
        const auto size = std::filesystem::file_size(arg(2), ec);
        if (a.size() > 3 && size < std::stoull(arg(3))) fail("file " + arg(2) + " is " + std::to_string(size) + " bytes");
      }
    } else if (kind == "popup" || kind == "nopopup") {
      const int n = g_ctx->OpenPopupStack.Size;
      if (kind == "popup" && n == 0) fail("no popup open");
      if (kind == "nopopup" && n != 0) fail(std::to_string(n) + " popup(s) open (active: " + activeWindows() + ")");
    } else if (kind == "sql") {
      const std::string v = sql(arg(2));
      if (!compare(v, arg(3), arg(4))) fail("\"" + arg(2) + "\" = " + v + ", expected " + arg(3) + " " + arg(4));
    } else if (kind == "setting") {
      const std::string v = setting(arg(2));
      if (!compare(v, arg(3), arg(4))) fail(arg(2) + " = " + v + ", expected " + arg(3) + " " + arg(4));
    } else if (kind == "toast") {
      bool any = false;
      for (size_t i = toastMark_; i < toasts_.size(); ++i) any |= toasts_[i].find(arg(2)) != std::string::npos;
      if (!any) {
        std::string all;
        for (size_t i = toastMark_; i < toasts_.size(); ++i) all += " [" + toasts_[i] + "]";
        fail("no toast containing \"" + arg(2) + "\" since mark;" + (all.empty() ? " none" : all));
      }
    } else if (kind == "toasts") {
      const std::string n = std::to_string(toasts_.size() - toastMark_);
      if (!compare(n, arg(2), arg(3))) fail(n + " toasts since mark, expected " + arg(2) + " " + arg(3));
    } else if (kind == "urls") {
      if (!compare(std::to_string(g_urlCount), arg(2), arg(3))) fail(std::to_string(g_urlCount) + " urls opened");
    } else if (kind == "url") {
      bool any = false;
      for (auto& u : g_urls) any |= u.find(arg(2)) != std::string::npos;
      if (!any) fail("no opened url containing " + arg(2));
    } else if (kind == "dialogs") {
      if (!compare(std::to_string(g_dialogCount), arg(2), arg(3))) fail(std::to_string(g_dialogCount) + " file dialogs requested");
    } else if (kind == "clipboard") {
      if (g_clipboard.find(arg(2)) == std::string::npos) fail("clipboard is \"" + g_clipboard + "\"");
    } else if (kind == "textinput" || kind == "notextinput") {
      const bool on = io().WantTextInput;
      if (kind == "textinput" && !on) fail("no text field active");
      if (kind == "notextinput" && on) fail("a text field is active");
    } else if (kind == "sidebar") {
      const bool collapsed = ui::app().sidebarCollapsed;
      if ((arg(2) == "collapsed") != collapsed) fail(std::string("sidebar is ") + (collapsed ? "collapsed" : "expanded"));
    } else if (kind == "wallpaper") {
      const bool on = ui::app().wallpaperOnly;
      if ((arg(2) == "on") != on) fail(std::string("wallpaper-only is ") + (on ? "on" : "off"));
    } else if (kind == "state") {
      // assert state <key> <op> <value>: the current route's location.state JSON.
      const auto& st = ui::currentRoute().state;
      std::string v = "null";
      if (st.is_object() && st.contains(arg(2))) v = st[arg(2)].is_string() ? st[arg(2)].get<std::string>() : st[arg(2)].dump();
      if (!compare(v, arg(3), arg(4))) fail(arg(2) + " = " + v);
    } else {
      throw Failure{"unknown assert kind " + kind};
    }
  } else {
    throw Failure{"unknown command " + cmd};
  }
}

int Runner::run(const std::string& path) {
  std::ifstream f(path);
  if (!f) {
    std::fprintf(stderr, "[qa] cannot open script %s\n", path.c_str());
    return 2;
  }
  scriptName_ = std::filesystem::path(path).stem().string();
  std::vector<Line> lines;
  {
    std::string s;
    int n = 0;
    while (std::getline(f, s)) {
      ++n;
      Line L;
      L.number = n;
      L.raw = s;
      L.args = tokenize(s);
      if (!L.args.empty()) lines.push_back(std::move(L));
    }
  }
  auto& bus = core::EventBus::instance();
  const auto toastSub = bus.subscribe(core::topics::kToast, [this](const nlohmann::json& p) {
    toasts_.push_back(p.is_object() ? p.value("text", std::string()) : p.dump());
  });

  // Warm-up frames: fonts, textures, measured layouts.
  frames(6);

  TestResult* cur = nullptr;
  bool skipping = false;
  const auto t0 = std::chrono::steady_clock::now();
  for (const Line& L : lines) {
    if (L.args[0] == "test") {
      { TestResult tr; tr.name = L.args.size() > 1 ? L.args[1] : "test@" + std::to_string(L.number); results_.push_back(tr); }
      cur = &results_.back();
      skipping = false;
      std::printf("[qa] TEST %s\n", cur->name.c_str());
      std::fflush(stdout);
      continue;
    }
    if (skipping) continue;
    if (cur == nullptr) {
      { TestResult tr; tr.name = "setup"; results_.push_back(tr); }
      cur = &results_.back();
    }
    try {
      exec(L, *cur);
    } catch (const Failure& e) {
      cur->failed = true;
      cur->message = e.message;
      cur->line = L.number;
      skipping = true;
      std::printf("[qa]   FAIL line %d: %s\n[qa]     > %s\n", L.number, e.message.c_str(), L.raw.c_str());
      // Leave evidence: a screenshot of the failing state.
      std::string name = cur->name;
      for (char& c : name)
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '-' && c != '_') c = '_';
      cb_.writeScreenshot(renderer_, outPath("FAIL_" + name + ".png"));
      std::fflush(stdout);
    }
  }
  bus.unsubscribe(toastSub);

  int failed = 0;
  const std::string resultsPath = (std::filesystem::path(outDir_) / "results.tsv").string();
  std::ofstream out(resultsPath, std::ios::app);
  for (const TestResult& r : results_) {
    if (r.failed) ++failed;
    out << scriptName_ << '\t' << r.name << '\t' << (r.failed ? "FAIL" : "PASS") << '\t' << (r.failed ? "line " + std::to_string(r.line) + ": " + r.message : "")
        << '\n';
  }
  const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  std::printf("[qa] DONE %s: %zu tests, %d failed, %d frames, %.1fs\n", scriptName_.c_str(), results_.size(), failed, frame_, secs);
  std::fflush(stdout);
  return failed == 0 ? 0 : 1;
}

}  // namespace

bool active() { return g_active; }

void recordOpenUrl(const char* url) {
  ++g_urlCount;
  g_urls.emplace_back(url ? url : "");
  std::printf("[qa]   (open url suppressed: %s)\n", url ? url : "");
}

void answerFileDialog(int type, SDL_DialogFileCallback callback, void* userdata) {
  ++g_dialogCount;
  std::string reply;
  if (!g_dialogReplies.empty()) {
    reply = g_dialogReplies.front();
    g_dialogReplies.pop_front();
  }
  std::printf("[qa]   (file dialog type %d suppressed, answering %s)\n", type, reply.empty() ? "cancel" : reply.c_str());
  // Like the real dialog: the answer arrives later, on the UI thread.
  core::MainQueue::instance().post([callback, userdata, reply] {
    const char* list[2] = {reply.empty() ? nullptr : reply.c_str(), nullptr};
    callback(userdata, list, -1);
  });
}

std::string prepare() {
  const char* s = std::getenv("SHIBA_QA_SCRIPT");
  if (s == nullptr || *s == '\0') return "";
  // Screenshot semantics everywhere else: offline accounts, no session resolve,
  // synchronous loaders, files never opened in other apps.
  setenv("SHIBA_SCREENSHOT", "qa", 1);
  g_active = true;
  return s;
}

int run(const std::string& scriptPath, SDL_Window* window, SDL_Renderer* renderer, const Callbacks& cb) {
  g_ctx = ImGui::GetCurrentContext();
  g_ctx->TestEngineHookItems = true;
  shibaQaImGuiHooks().itemAdd = &onItemAdd;
  shibaQaImGuiHooks().itemInfo = &onItemInfo;
  // Never touch the real clipboard or shell.
  ImGuiPlatformIO& pio = ImGui::GetPlatformIO();
  pio.Platform_SetClipboardTextFn = [](ImGuiContext*, const char* text) { g_clipboard = text ? text : ""; };
  pio.Platform_GetClipboardTextFn = [](ImGuiContext*) -> const char* { return g_clipboard.c_str(); };
  pio.Platform_OpenInShellFn = [](ImGuiContext*, const char* path) {
    recordOpenUrl(path);
    return true;
  };

  std::string outDir;
  if (const char* o = std::getenv("SHIBA_QA_OUT"); o && *o) outDir = o;
  else outDir = std::filesystem::temp_directory_path().string();
  std::error_code ec;
  std::filesystem::create_directories(outDir, ec);

  int w = 0, h = 0;
  SDL_GetWindowSizeInPixels(window, &w, &h);
  SDL_Texture* target = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, w, h);
  if (target == nullptr || !SDL_SetRenderTarget(renderer, target)) {
    SDL_Log("QA: off-screen target failed: %s", SDL_GetError());
    return 2;
  }
  int code = 0;
  {
    Runner r(window, renderer, cb, outDir);
    code = r.run(scriptPath);
  }
  SDL_SetRenderTarget(renderer, nullptr);
  SDL_DestroyTexture(target);
  shibaQaImGuiHooks() = ShibaQaImGuiHooks{};
  g_ctx->TestEngineHookItems = false;
  return code;
}

}  // namespace qa

#endif  // !SHIBA_RELEASE_IDENTITY
