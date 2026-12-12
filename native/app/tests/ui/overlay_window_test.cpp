// The timer overlay's window and its place next to the in-app corner, driven
// through SDL's dummy video driver: nothing appears on screen.
#include <SDL3/SDL.h>
#include <doctest/doctest.h>
#include <imgui.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <memory>

#include "overlay_window.hpp"
#include "shiba/core/events.hpp"
#include "shiba/core/main_queue.hpp"
#include "shiba/core/stores/clock.hpp"
#include "shiba/core/stores/overlay_pins.hpp"
#include "shiba/core/stores/store_context.hpp"
#include "shiba/core/stores/timers.hpp"
#include "shiba/core/time_util.hpp"
#include "shiba/ui/app_context.hpp"
#include "shiba/ui/overlay.hpp"
#include "shiba/ui/quick_timers.hpp"
#include "shiba/ui/ui.hpp"

using namespace shiba;

namespace {

struct Fixture {
  std::filesystem::path dir;
  std::unique_ptr<core::StoreContext> ctx;
  ImGuiContext* imgui = nullptr;
  std::unique_ptr<OverlayWindow> overlay;
  int opened = 0;
  core::EventBus::SubscriptionId sub{};

  Fixture() {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
    REQUIRE(SDL_Init(SDL_INIT_VIDEO));
    REQUIRE(std::string(SDL_GetCurrentVideoDriver()) == "dummy");
    dir = std::filesystem::temp_directory_path() /
          ("shiba-overlay-tests-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(dir);
    ctx = std::make_unique<core::StoreContext>(dir);
    REQUIRE(ctx->open());
    imgui = ImGui::CreateContext();
    ui::InitOptions opts;
    opts.assetsDir = SHIBA_ASSETS_DIR;
    opts.userDataDir = dir.string();
    ui::app().stores = ctx.get();
    ui::init(opts);
    ui::overlay::init();
    sub = core::EventBus::instance().subscribe(core::topics::kOverlayOpenTimer,
                                               [this](const nlohmann::json&) { ++opened; });
    core::EventBus::instance().publish(core::topics::kIdentityChanged);  // the shared model reloads
    overlay = std::make_unique<OverlayWindow>();
    overlay->setEnabled(true);
  }
  ~Fixture() {
    core::EventBus::instance().unsubscribe(sub);
    overlay.reset();
    ui::quick::setOverlayShowing(false);
    ImGui::SetCurrentContext(imgui);
    ui::shutdown();
    ImGui::DestroyContext(imgui);
    ui::app().stores = nullptr;
    ctx.reset();
    SDL_Quit();
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
  }

  core::Database& db() { return *ctx->db(); }

  std::string pinnedTimer(const char* name) {
    TimerFormInput in;
    in.name = name;
    const auto t = core::createTimer(db(), in);
    REQUIRE(t);
    core::setOverlayPin(db(), "t:" + t->id, true);
    return t->id;
  }
  bool running(const std::string& id) {
    for (const auto& t : core::listTimers(db()))
      if (t.id == id) return t.runningSince.has_value();
    return false;
  }
  SDL_WindowID windowId() {
    int n = 0;
    SDL_Window** all = SDL_GetWindows(&n);
    SDL_WindowID id = 0;
    for (int i = 0; i < n; ++i)
      if (overlay->ownsWindow(all[i])) id = SDL_GetWindowID(all[i]);
    SDL_free(all);
    return id;
  }
  void frames(int n) {
    for (int i = 0; i < n; ++i) overlay->update();
  }
  void motion(float x, float y) {
    SDL_Event ev{};
    ev.type = SDL_EVENT_MOUSE_MOTION;
    ev.motion.windowID = windowId();
    ev.motion.x = x;
    ev.motion.y = y;
    overlay->processEvent(ev);
  }
  void button(bool down, float x, float y) {
    SDL_Event ev{};
    ev.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    ev.button.button = SDL_BUTTON_LEFT;
    ev.button.down = down;
    ev.button.windowID = windowId();
    ev.button.x = x;
    ev.button.y = y;
    overlay->processEvent(ev);
  }
  void click(float x, float y) {
    button(true, x, y);
    button(false, x, y);
    frames(4);
  }
};

// One 288x58 card: cover and text on the left, play and pin 32 px squares.
constexpr float kPinX = 288 - 13 - 16, kPlayX = 288 - 13 - 32 - 10 - 16, kRowY = 29, kNameX = 90;

}  // namespace

TEST_CASE("overlay clicks act where they land, whatever the pointer did before") {
  Fixture f;
  const std::string id = f.pinnedTimer("Deep work");
  f.overlay->setMainFocused(false);
  f.frames(3);
  REQUIRE(ui::quick::overlayShowing());

  // The pointer was last seen on the card's name; the click is on play.
  f.motion(kNameX, kRowY);
  f.frames(2);
  f.click(kPlayX, kRowY);
  CHECK(f.running(id));
  CHECK(f.opened == 0);

  f.motion(kNameX, kRowY);
  f.frames(2);
  f.click(kPlayX, kRowY);
  CHECK_FALSE(f.running(id));
  CHECK(f.opened == 0);

  // Around and between the buttons: nothing happens.
  f.click(kPlayX + 21, kRowY);
  f.click(kPlayX, 5);
  f.click(kPinX + 20, kRowY);
  f.click(kPlayX - 20, kRowY);
  CHECK(f.opened == 0);
  CHECK_FALSE(f.running(id));

  // The name opens the timer.
  f.click(kNameX, kRowY);
  CHECK(f.opened == 1);

  f.motion(kNameX, kRowY);
  f.frames(2);
  f.click(kPinX, kRowY);
  CHECK(core::listOverlayPins(f.db()).empty());
  CHECK(f.opened == 1);
  SDL_Delay(300);
  f.frames(2);
  CHECK_FALSE(ui::quick::overlayShowing());
}

TEST_CASE("the overlay shows exactly while the main window is not in use") {
  Fixture f;
  f.pinnedTimer("Deep work");
  f.overlay->setMainFocused(true);
  f.frames(2);
  CHECK_FALSE(ui::quick::overlayShowing());
  f.overlay->setMainFocused(false);
  f.frames(2);
  CHECK(ui::quick::overlayShowing());

  // Focus arriving during a press is applied once the press is over.
  f.button(true, kPlayX, kRowY);
  f.frames(1);
  f.overlay->setMainFocused(true);
  f.frames(1);
  CHECK(ui::quick::overlayShowing());
  f.button(false, kPlayX, kRowY);
  f.frames(3);
  SDL_Delay(300);
  CHECK(f.overlay->timeoutMs() <= 1000);
  f.frames(1);
  CHECK_FALSE(ui::quick::overlayShowing());

  // A release that never arrives does not hold it up either.
  f.overlay->setMainFocused(false);
  f.frames(3);
  f.button(true, kPlayX, kRowY);
  f.frames(4);
  f.overlay->setMainFocused(true);
  f.frames(2);
  CHECK_FALSE(ui::quick::overlayShowing());

  f.overlay->setMainFocused(false);
  f.frames(2);
  CHECK(ui::quick::overlayShowing());
  f.overlay->setEnabled(false);
  f.frames(1);
  CHECK_FALSE(ui::quick::overlayShowing());
}

TEST_CASE("quick timers: active first, recent by last use, starting pins") {
  Fixture f;
  std::vector<std::string> ids;
  for (const char* n : {"one", "two", "three", "four"}) {
    TimerFormInput in;
    in.name = n;
    ids.push_back(core::createTimer(f.db(), in)->id);
    SDL_Delay(3);
  }
  CountdownTimerFormInput c;
  c.name = "tea";
  c.durationMs = 180000;
  REQUIRE(core::createCountdownTimer(f.db(), c));
  SDL_Delay(3);
  ui::quick::togglePlay("t:" + ids[1]);
  auto g = ui::quick::groups(core::nowMs(), 3);
  REQUIRE(g.active.size() == 1);
  CHECK(g.active[0].name == "two");
  CHECK(g.active[0].pinned);
  REQUIRE(g.recent.size() == 3);
  CHECK(g.recent[0].name == "tea");
  CHECK(g.recent[1].name == "four");
  SDL_Delay(3);
  ui::quick::togglePlay("t:" + ids[1]);
  g = ui::quick::groups(core::nowMs(), 3);
  CHECK(g.active.empty());
  CHECK(g.recent[0].name == "two");
  CHECK(ui::quick::msToNextTick(g.recent) == -1);
}
