#include <shiba/platform/overlay.hpp>

#include <windows.h>

namespace shiba::platform {

namespace {

HWND hwndOf(NativeWindow w) {
  HWND hwnd = static_cast<HWND>(w.handle);
  return hwnd && IsWindow(hwnd) ? hwnd : nullptr;
}

void setExStyle(HWND hwnd, LONG_PTR add, LONG_PTR remove) {
  LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
  SetWindowLongPtrW(hwnd, GWL_EXSTYLE, (ex | add) & ~remove);
  SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
               SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

}  // namespace

bool configureOverlayWindow(NativeWindow w) {
  HWND hwnd = hwndOf(w);
  if (!hwnd) return false;
  // skipTaskbar + focusable:false + alwaysOnTop. WS_EX_LAYERED stays on so
  // WS_EX_TRANSPARENT can toggle click-through; alpha 255 keeps it fully drawn.
  setExStyle(hwnd, WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_LAYERED, WS_EX_APPWINDOW);
  SetLayeredWindowAttributes(hwnd, 0, 255, LWA_ALPHA);
  SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
  return setClickThrough(w, true);  // TS default
}

bool setClickThrough(NativeWindow w, bool clickThrough) {
  HWND hwnd = hwndOf(w);
  if (!hwnd) return false;
  if (clickThrough)
    setExStyle(hwnd, WS_EX_TRANSPARENT | WS_EX_LAYERED, 0);
  else
    setExStyle(hwnd, 0, WS_EX_TRANSPARENT);
  return true;
}

bool showWithoutActivating(NativeWindow w) {
  HWND hwnd = hwndOf(w);
  if (!hwnd) return false;
  // Visibility stays SDL's business: only re-assert the topmost z-order.
  SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
  return true;
}

void* createOverlayPanel(int, int) { return nullptr; }
void releaseOverlayPanel(void*) {}

}  // namespace shiba::platform
