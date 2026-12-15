// The active identity (src/main/store/identity.ts). auth.json lives at the
// <userData> root, NOT inside a data dir, because it decides which data dir is
// active: guest data stays in <userData>/data, each account gets
// <userData>/accounts/<userId>/data.
//
// The file format is kept byte for byte:
//   {
//     "mode": "account",
//     "userId": "c8673a9a-...",
//     "skipLogin": true,
//     "guestDataClaimedBy": null
//   }
// (JSON.stringify(state, null, 2), no trailing newline; unknown keys read from
// the file are kept by claimGuestData and dropped by setIdentity, as in TS.)
//
// This class only reads and writes auth.json. Switching the open database and
// publishing topics::kIdentityChanged is StoreContext's job (stores/store_context.hpp).
// Thread-safe.
#pragma once

#include <filesystem>
#include <mutex>
#include <optional>
#include <string>

#include <nlohmann/json.hpp>

#include "shiba/core/models.hpp"

namespace shiba::core {

class Identity {
 public:
  explicit Identity(std::filesystem::path userDataDir);

  const std::filesystem::path& userDataDir() const { return userData_; }

  AuthState getAuthState();

  // Switch the active identity. 'guest' always clears the userId. `skipLogin`
  // controls whether the login screen is shown next: login/guest set it true,
  // logout sets it false while still switching to the guest data dir so nothing
  // is deleted. guestDataClaimedBy survives every switch.
  AuthState setIdentity(AuthMode mode, const std::optional<std::string>& userId, bool skipLogin = true);

  // Record that `userId` adopted this machine's guest data. First writer wins.
  AuthState claimGuestData(const std::string& userId);

  // Root of the current identity's local data (<userData> or accounts/<id>).
  std::filesystem::path identityRoot();

  // Forget the cached state so the next call re-reads auth.json.
  void reload();

  // Empty when the last write of auth.json succeeded.
  std::string lastWriteError();

 private:
  const AuthState& load();
  void persist();

  std::filesystem::path userData_;
  std::mutex mutex_;
  std::optional<AuthState> current_;
  nlohmann::ordered_json extras_ = nlohmann::ordered_json::object();
  std::string lastWriteError_;
};

}  // namespace shiba::core
