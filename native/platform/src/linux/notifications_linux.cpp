// libnotify on a private GLib main loop thread: action callbacks arrive on the
// thread-default context of the thread that created the D-Bus proxy, and the
// app has no GLib loop of its own.
#include <shiba/platform/notifications.hpp>

#include <mutex>

#if defined(SHIBA_HAVE_LINUX_DEPS)
#include <libnotify/notify.h>

#include <future>
#include <thread>
#endif

namespace shiba::platform {

#if defined(SHIBA_HAVE_LINUX_DEPS)

namespace {

std::mutex gMutex;
NotificationClickHandler gHandler;
GMainContext* gContext = nullptr;
GMainLoop* gLoop = nullptr;
std::thread gThread;
bool gInitOk = false;

struct Job {
  std::string title;
  std::string body;
  std::optional<std::string> actionId;
};

void onAction(NotifyNotification*, char*, gpointer data) {
  const char* action = static_cast<const char*>(data);
  NotificationClickHandler handler;
  {
    std::lock_guard<std::mutex> lock(gMutex);
    handler = gHandler;
  }
  if (handler && action) handler(action);
}

void onClosed(NotifyNotification* n, gpointer) { g_object_unref(n); }

gboolean showJob(gpointer data) {
  auto* job = static_cast<Job*>(data);
  NotifyNotification* n = notify_notification_new(job->title.c_str(), job->body.c_str(), nullptr);
  if (job->actionId) {
    // "default" is the click on the notification body.
    notify_notification_add_action(n, "default", "Open", onAction, g_strdup(job->actionId->c_str()), g_free);
  }
  g_signal_connect(n, "closed", G_CALLBACK(onClosed), nullptr);
  GError* error = nullptr;
  if (!notify_notification_show(n, &error)) {
    if (error) g_error_free(error);
    g_object_unref(n);
  }
  return G_SOURCE_REMOVE;
}

void freeJob(gpointer data) { delete static_cast<Job*>(data); }

gboolean quitLoop(gpointer) {
  g_main_loop_quit(gLoop);
  return G_SOURCE_REMOVE;
}

// Caller holds gMutex.
bool ensureThread() {
  if (gThread.joinable()) return gInitOk;
  gContext = g_main_context_new();
  gLoop = g_main_loop_new(gContext, FALSE);
  std::promise<bool> ready;
  std::future<bool> readyFuture = ready.get_future();
  gThread = std::thread([&ready] {
    g_main_context_push_thread_default(gContext);
    bool ok = notify_init("Shiba Track");
    ready.set_value(ok);
    if (ok) {
      g_main_loop_run(gLoop);
      notify_uninit();
    }
    g_main_context_pop_thread_default(gContext);
  });
  gInitOk = readyFuture.get();
  return gInitOk;
}

}  // namespace

bool notificationsSupported() {
  std::lock_guard<std::mutex> lock(gMutex);
  return ensureThread();
}

void initNotifications(NotificationClickHandler onClick) {
  std::lock_guard<std::mutex> lock(gMutex);
  gHandler = std::move(onClick);
  ensureThread();
}

bool notify(const std::string& title, const std::string& body, const std::optional<std::string>& actionId) {
  std::lock_guard<std::mutex> lock(gMutex);
  if (!ensureThread()) return false;
  g_main_context_invoke_full(gContext, G_PRIORITY_DEFAULT, showJob, new Job{title, body, actionId}, freeJob);
  return true;
}

void shutdownNotifications() {
  std::lock_guard<std::mutex> lock(gMutex);
  if (!gThread.joinable()) return;
  if (gInitOk) g_main_context_invoke(gContext, quitLoop, nullptr);
  gThread.join();
  g_main_loop_unref(gLoop);
  g_main_context_unref(gContext);
  gLoop = nullptr;
  gContext = nullptr;
  gInitOk = false;
}

#else  // built without libnotify

bool notificationsSupported() { return false; }
void initNotifications(NotificationClickHandler) {}
bool notify(const std::string&, const std::string&, const std::optional<std::string>&) { return false; }
void shutdownNotifications() {}

#endif

}  // namespace shiba::platform
