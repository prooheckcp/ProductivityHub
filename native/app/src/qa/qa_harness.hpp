// QA harness: scripted input for the main window, dev builds only.
//
//   SHIBA_QA_SCRIPT=<file.qa> [SHIBA_QA_OUT=<dir>] [SHIBA_QA_DICT=<labels.txt>]
//   SHIBA_USER_DATA_DIR=<scratch copy> "Shiba Track.app/Contents/MacOS/Shiba Track"
//
// Runs the normal UI in the hidden window, off-screen like screenshot mode
// (no engine, tray, heartbeat server, overlay window or network), and feeds
// Dear ImGui input events frame by frame from the script. Items are found
// through Dear ImGui's test-engine ItemAdd hook (app/qa_imgui/): a click target
// is an item whose ID equals the hash of the given ID string in the item's own
// ID scope, so `click "/todo"` finds the sidebar link created with
// GetID("/todo"), whatever window or PushID scope it sits in.
//
// Scripts live in native/scripts/qa/*.qa; native/scripts/qa/run_qa.py runs
// them all against a fresh data copy and prints the pass/fail table.
//
// Script language: one command per line, "# " starts a comment, "quoted args"
// may hold spaces, ${var} / $var+N expand variables (${out} = output folder).
//   test "<name>"                       starts a test (a failing line skips to the next test)
//   route <path> | wait <frames> | waitms <ms>
//   click|rclick|dclick|hover "<q>" [in <window>] [index N] [at X Y] [force] [optional]
//   clickat|rclickat|moveto X Y   press|release   drag "<q>" dx dy   dragat x y dx dy   wheel dy [at x y]
//   type "<text>" | key <Name> | selectall
//   screenshot <name> | zoom x y w h factor <name> | dump [window] | log "<text>" | checkglyphs [n]
//   let <var> sql "<SELECT>" | setting <key> | toasts | urls | dialogs | route | pixhash [x y w h] | count "<q>"
//   dialogreply cancel|<path>   publish <topic> [json]   rmfile <name>   marktoasts   fontdensity on|off
//   assert route|routeprefix|item|noitem|enabled|disabled|count|window|nowindow|modal|nomodal|popup|nopopup|
//          sql|setting|toast|toasts|urls|url|dialogs|clipboard|textinput|notextinput|sidebar|wallpaper|
//          state|file|nofile ...   (compare ops: == != >= <= > < ~ !~)
// Queries <q>: an ID string ("##add", "Save##form", "/todo"), "scope>>label"
// (one PushID level), "int:N" (PushID(int)), "#0xHEX", or a visible label.
#pragma once

#if !defined(SHIBA_RELEASE_IDENTITY)

#include <SDL3/SDL.h>

#include <string>

namespace qa {

struct Callbacks {
  void (*renderFrame)(SDL_Renderer*, bool fixedStep);
  bool (*writeScreenshot)(SDL_Renderer*, const std::string& path);
};

// Path of the script to run ("" when SHIBA_QA_SCRIPT is unset). When set, also
// puts the process in screenshot semantics for the subsystems that check
// SHIBA_SCREENSHOT (offline accounts, synchronous loaders, frozen scene clock).
std::string prepare();
// Runs the script; returns the process exit code (0 = every test passed).
int run(const std::string& scriptPath, SDL_Window* window, SDL_Renderer* renderer, const Callbacks& cb);

}  // namespace qa

#endif
