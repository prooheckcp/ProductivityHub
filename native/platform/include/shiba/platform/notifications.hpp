// OS notifications. Replaces Electron `new Notification({title, body}).show()`
// in clockWatcher, deadlineNotifier, calendarWatcher, recurringTaskWatcher and
// store/achievements.
#pragma once

#include <functional>
#include <optional>
#include <string>

namespace shiba::platform {

// Called when the user clicks a notification that carried an action id.
// Runs on an arbitrary thread; post to core::MainQueue before touching UI.
using NotificationClickHandler = std::function<void(const std::string& actionId)>;

// Optional early setup: installs the click handler and, on macOS, asks for
// permission (once per install; the OS remembers the answer). Call it before
// the event loop starts so a click that launched the app is not lost. notify()
// works without it.
void initNotifications(NotificationClickHandler onClick = {});

// Whether this process can show notifications at all. macOS: false when not
// running from an .app bundle (UNUserNotificationCenter needs one), e.g. tests.
bool notificationsSupported();

// Shows a notification. Never blocks on the user. Returns false when it could
// not be handed to the OS (unsupported, unbundled, denied). Thread safe.
bool notify(const std::string& title, const std::string& body,
            const std::optional<std::string>& actionId = std::nullopt);

// Releases OS resources (Windows notify icon, Linux GLib thread). Optional.
void shutdownNotifications();

}  // namespace shiba::platform
