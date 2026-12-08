#include <shiba/platform/foreground.hpp>

#import <AppKit/AppKit.h>
#include <CoreGraphics/CoreGraphics.h>

#include <mutex>

#include "common/platform_detail.hpp"

namespace shiba::platform {

namespace {

std::string toStd(NSString* s) { return s ? std::string(s.UTF8String ?: "") : std::string(); }

std::optional<ForegroundApp> fromRunningApp(NSRunningApplication* app) {
  if (!app) return std::nullopt;
  ForegroundApp out;
  // The TS AppleScript always fell through to System Events' process name
  // (its `name of (path to frontmost application) as text` line throws), which
  // is the executable name: "Code" for Visual Studio Code, "RobloxPlayer" for
  // Roblox. Matching it keeps app names in old and new sessions identical.
  if (app.executableURL) out.name = toStd(app.executableURL.lastPathComponent);
  if (out.name.empty()) out.name = toStd(app.localizedName);
  out.name = detail::stripDotApp(out.name);
  if (out.name.empty()) return std::nullopt;
  // System Events' `POSIX path of (file of p)`: the bundle path, no trailing slash.
  if (app.bundleURL) out.path = detail::stripTrailingSlash(toStd(app.bundleURL.path));
  return out;
}

}  // namespace

struct ForegroundWatcher::Impl {
  std::mutex mutex;
  Callback callback;
  bool running = false;
  bool hasReported = false;
  std::optional<ForegroundApp> current;
  NSOperationQueue* queue = nil;
  NSMutableArray<id>* observers = nil;

  // Runs on `queue` (serial).
  void deliver(const std::optional<ForegroundApp>& app) {
    Callback cb;
    {
      std::lock_guard<std::mutex> lock(mutex);
      if (!running) return;
      if (hasReported && current == app) return;
      hasReported = true;
      current = app;
      cb = callback;
    }
    if (cb) cb(app);
  }
};

ForegroundWatcher::ForegroundWatcher() : impl_(std::make_unique<Impl>()) {}
ForegroundWatcher::~ForegroundWatcher() { stop(); }

bool ForegroundWatcher::start(Callback callback) {
  stop();
  Impl* impl = impl_.get();
  @autoreleasepool {
    {
      std::lock_guard<std::mutex> lock(impl->mutex);
      impl->callback = std::move(callback);
      impl->running = true;
      impl->hasReported = false;
      impl->current.reset();
    }
    impl->queue = [[NSOperationQueue alloc] init];
    impl->queue.maxConcurrentOperationCount = 1;
    impl->queue.name = @"shiba.foreground";
    impl->observers = [NSMutableArray array];

    NSNotificationCenter* center = [[NSWorkspace sharedWorkspace] notificationCenter];
    [impl->observers addObject:[center addObserverForName:NSWorkspaceDidActivateApplicationNotification
                                                   object:nil
                                                    queue:impl->queue
                                               usingBlock:^(NSNotification* note) {
                                                 NSRunningApplication* app = note.userInfo[NSWorkspaceApplicationKey];
                                                 impl->deliver(fromRunningApp(app));
                                               }]];
    // Fast user switching: nothing of ours is in front while another session is.
    [impl->observers addObject:[center addObserverForName:NSWorkspaceSessionDidResignActiveNotification
                                                   object:nil
                                                    queue:impl->queue
                                               usingBlock:^(NSNotification*) {
                                                 impl->deliver(std::nullopt);
                                               }]];
    [impl->observers addObject:[center addObserverForName:NSWorkspaceSessionDidBecomeActiveNotification
                                                   object:nil
                                                    queue:impl->queue
                                               usingBlock:^(NSNotification*) {
                                                 impl->deliver(fromRunningApp(
                                                     [[NSWorkspace sharedWorkspace] frontmostApplication]));
                                               }]];
    [impl->queue addOperationWithBlock:^{
      impl->deliver(fromRunningApp([[NSWorkspace sharedWorkspace] frontmostApplication]));
    }];
  }
  return true;
}

void ForegroundWatcher::stop() {
  Impl* impl = impl_.get();
  if (!impl->queue) return;
  @autoreleasepool {
    NSNotificationCenter* center = [[NSWorkspace sharedWorkspace] notificationCenter];
    for (id observer in impl->observers) [center removeObserver:observer];
    impl->observers = nil;
    {
      std::lock_guard<std::mutex> lock(impl->mutex);
      impl->running = false;
    }
    [impl->queue cancelAllOperations];
    [impl->queue waitUntilAllOperationsAreFinished];
    impl->queue = nil;
    std::lock_guard<std::mutex> lock(impl->mutex);
    impl->callback = nullptr;
  }
}

bool ForegroundWatcher::running() const {
  std::lock_guard<std::mutex> lock(impl_->mutex);
  return impl_->running;
}

std::optional<ForegroundApp> ForegroundWatcher::current() const {
  std::lock_guard<std::mutex> lock(impl_->mutex);
  return impl_->current;
}

std::optional<ForegroundApp> queryForegroundApp() {
  @autoreleasepool {
    return fromRunningApp([[NSWorkspace sharedWorkspace] frontmostApplication]);
  }
}

double idleSeconds() {
  double s = CGEventSourceSecondsSinceLastEventType(kCGEventSourceStateCombinedSessionState, kCGAnyInputEventType);
  return s > 0 ? s : 0;
}

}  // namespace shiba::platform
