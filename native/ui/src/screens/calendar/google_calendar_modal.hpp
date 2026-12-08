// Port of features/calendar/GoogleCalendarModal.tsx + .css: connect,
// disconnect, sync and the bring-your-own OAuth client setup.
#pragma once

#include <functional>
#include <optional>
#include <string>

#include "shiba/core/models.hpp"

namespace shiba::ui::calendar {

class GoogleCalendarModal {
 public:
  struct Callbacks {
    std::function<void()> onConnect;
    std::function<void()> onDisconnect;
    std::function<void()> onSync;
    std::function<void(const std::string&, const std::string&)> onSetCredentials;
    std::function<void()> onClearCredentials;
  };
  void open(const std::optional<GoogleCalendarState>& google);
  void close() { open_ = false; }
  bool isOpen() const { return open_; }
  // `available`: false when the accounts module hasn't created the Google
  // client (services().google is null): every action is disabled.
  void draw(const std::optional<GoogleCalendarState>& google, bool available, const Callbacks& cb);

 private:
  bool open_ = false;
  bool showCredentials_ = false;
  std::optional<GoogleCalendarStatus> lastStatus_;
  std::string clientId_, clientSecret_;
};

}  // namespace shiba::ui::calendar
