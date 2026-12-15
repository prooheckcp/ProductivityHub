#include <shiba/platform/overlay.hpp>

#if defined(SHIBA_HAVE_LINUX_DEPS)
#include "linux/x11_util.hpp"
#if defined(SHIBA_HAVE_XSHAPE)
#include <X11/extensions/shape.h>
#endif
#endif

namespace shiba::platform {

#if defined(SHIBA_HAVE_LINUX_DEPS)

namespace {

constexpr long kNetWmStateAdd = 1;

bool target(NativeWindow w, Display*& d, Window& win) {
  d = static_cast<Display*>(w.x11Display);
  win = static_cast<Window>(w.x11Window);
  return d && win;
}

void addStates(Display* d, Window win, Atom a, Atom b) {
  Atom netWmState = XInternAtom(d, "_NET_WM_STATE", False);
  XWindowAttributes attrs{};
  XGetWindowAttributes(d, win, &attrs);
  if (attrs.map_state == IsUnmapped) {
    // The window manager reads the property when the window is mapped.
    auto current = detail::getLongProperty(d, win, netWmState, XA_ATOM);
    for (Atom s : {a, b}) {
      bool present = false;
      for (unsigned long c : current) present = present || c == s;
      if (!present) current.push_back(s);
    }
    std::vector<long> data(current.begin(), current.end());
    XChangeProperty(d, win, netWmState, XA_ATOM, 32, PropModeReplace,
                    reinterpret_cast<const unsigned char*>(data.data()), static_cast<int>(data.size()));
    return;
  }
  XEvent ev{};
  ev.xclient.type = ClientMessage;
  ev.xclient.window = win;
  ev.xclient.message_type = netWmState;
  ev.xclient.format = 32;
  ev.xclient.data.l[0] = kNetWmStateAdd;
  ev.xclient.data.l[1] = static_cast<long>(a);
  ev.xclient.data.l[2] = static_cast<long>(b);
  ev.xclient.data.l[3] = 1;  // source: normal application
  XSendEvent(d, DefaultRootWindow(d), False, SubstructureRedirectMask | SubstructureNotifyMask, &ev);
}

}  // namespace

bool configureOverlayWindow(NativeWindow w) {
  Display* d;
  Window win;
  if (!target(w, d, win)) return false;
  // Always on top + on every workspace, and out of the taskbar and pager.
  addStates(d, win, XInternAtom(d, "_NET_WM_STATE_ABOVE", False), XInternAtom(d, "_NET_WM_STATE_STICKY", False));
  addStates(d, win, XInternAtom(d, "_NET_WM_STATE_SKIP_TASKBAR", False),
            XInternAtom(d, "_NET_WM_STATE_SKIP_PAGER", False));
  long allDesktops = 0xFFFFFFFF;
  XChangeProperty(d, win, XInternAtom(d, "_NET_WM_DESKTOP", False), XA_CARDINAL, 32, PropModeReplace,
                  reinterpret_cast<const unsigned char*>(&allDesktops), 1);
  XFlush(d);
  return setClickThrough(w, true);  // TS default
}

bool setClickThrough(NativeWindow w, bool clickThrough) {
  Display* d;
  Window win;
  if (!target(w, d, win)) return false;
#if defined(SHIBA_HAVE_XSHAPE)
  int eventBase = 0, errorBase = 0;
  if (!XShapeQueryExtension(d, &eventBase, &errorBase)) return false;
  if (clickThrough) {
    // Empty input region: pointer events fall through to whatever is below.
    XShapeCombineRectangles(d, win, ShapeInput, 0, 0, nullptr, 0, ShapeSet, Unsorted);
  } else {
    XShapeCombineMask(d, win, ShapeInput, 0, 0, None, ShapeSet);  // back to the full window
  }
  XFlush(d);
  return true;
#else
  return false;
#endif
}

bool showWithoutActivating(NativeWindow w) {
  Display* d;
  Window win;
  if (!target(w, d, win)) return false;
  XRaiseWindow(d, win);
  XFlush(d);
  return true;
}

#else  // built without X11

bool configureOverlayWindow(NativeWindow) { return false; }
bool setClickThrough(NativeWindow, bool) { return false; }
bool showWithoutActivating(NativeWindow) { return false; }

#endif

void* createOverlayPanel(int, int) { return nullptr; }
void releaseOverlayPanel(void*) {}

}  // namespace shiba::platform
