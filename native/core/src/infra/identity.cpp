#include "shiba/core/identity.hpp"

#include "infra/file_util.hpp"
#include "shiba/core/enums.hpp"
#include "shiba/core/json_models.hpp"
#include "shiba/core/paths.hpp"

namespace shiba::core {

Identity::Identity(std::filesystem::path userDataDir) : userData_(std::move(userDataDir)) {}

const AuthState& Identity::load() {
  if (current_) return *current_;
  AuthState state;  // DEFAULT_STATE
  extras_ = nlohmann::ordered_json::object();
  if (auto raw = files::readFile(authFilePath(userData_))) {
    auto parsed = nlohmann::ordered_json::parse(*raw, nullptr, false);
    if (!parsed.is_discarded() && parsed.is_object()) {
      // { ...DEFAULT_STATE, ...parsed }
      state = parsed.get<AuthState>();
      for (auto it = parsed.begin(); it != parsed.end(); ++it) {
        const std::string& k = it.key();
        if (k != "mode" && k != "userId" && k != "skipLogin" && k != "guestDataClaimedBy") extras_[k] = it.value();
      }
    }
  }
  current_ = state;
  return *current_;
}

void Identity::persist() {
  nlohmann::ordered_json j = *current_;
  for (auto it = extras_.begin(); it != extras_.end(); ++it) j[it.key()] = it.value();
  std::string err;
  if (!files::writeFileAtomic(authFilePath(userData_), dumpLikeJs(j), &err)) {
    lastWriteError_ = err;
  } else {
    lastWriteError_.clear();
  }
}

AuthState Identity::getAuthState() {
  std::lock_guard<std::mutex> lk(mutex_);
  return load();
}

AuthState Identity::setIdentity(AuthMode mode, const std::optional<std::string>& userId, bool skipLogin) {
  std::lock_guard<std::mutex> lk(mutex_);
  const AuthState previous = load();
  AuthState next;
  next.mode = mode;
  next.userId = mode == AuthMode::Account ? userId : std::nullopt;
  next.skipLogin = skipLogin;
  // Survives every identity switch: it is a fact about this machine's guest
  // pool, not about who is currently signed in. Dropping it here would let the
  // next account re-adopt the same guest data all over again.
  next.guestDataClaimedBy = previous.guestDataClaimedBy;
  current_ = next;
  extras_ = nlohmann::ordered_json::object();  // a fresh object literal in TS
  persist();
  return *current_;
}

AuthState Identity::claimGuestData(const std::string& userId) {
  std::lock_guard<std::mutex> lk(mutex_);
  const AuthState state = load();
  if (!state.guestDataClaimedBy) {
    current_->guestDataClaimedBy = userId;
    persist();
  }
  return *current_;
}

std::filesystem::path Identity::identityRoot() {
  std::lock_guard<std::mutex> lk(mutex_);
  return identityRootFor(userData_, load());
}

void Identity::reload() {
  std::lock_guard<std::mutex> lk(mutex_);
  current_.reset();
}

std::string Identity::lastWriteError() {
  std::lock_guard<std::mutex> lk(mutex_);
  return lastWriteError_;
}

}  // namespace shiba::core
