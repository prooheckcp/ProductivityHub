// Small X11 helpers shared by the Linux foreground watcher and overlay.
#pragma once

#if defined(SHIBA_HAVE_LINUX_DEPS)

#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>

#include <optional>
#include <string>
#include <vector>

namespace shiba::platform::detail {

// Reads a 32-bit-format property (Window, CARDINAL, ATOM lists).
inline std::vector<unsigned long> getLongProperty(Display* d, Window w, Atom prop, Atom type) {
  Atom actualType = None;
  int actualFormat = 0;
  unsigned long count = 0, after = 0;
  unsigned char* data = nullptr;
  std::vector<unsigned long> out;
  if (XGetWindowProperty(d, w, prop, 0, 1024, False, type, &actualType, &actualFormat, &count, &after, &data) ==
          Success &&
      data) {
    if (actualType == type && actualFormat == 32) {
      // Xlib returns format-32 data as an array of long.
      const auto* longs = reinterpret_cast<const unsigned long*>(data);
      out.assign(longs, longs + count);
    }
    XFree(data);
  }
  return out;
}

// Ignores errors raised on `ours` (a window vanishing between the event and
// the property read is normal) and passes every other display's errors on to
// the handler that was installed before (SDL's).
class X11ErrorTrap {
 public:
  static void install(Display* ours);
  static void uninstall(Display* ours);
};

}  // namespace shiba::platform::detail

#endif
