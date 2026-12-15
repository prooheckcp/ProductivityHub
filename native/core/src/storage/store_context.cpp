#include "shiba/core/stores/store_context.hpp"

#include "shiba/core/bundle.hpp"
#include "shiba/core/events.hpp"
#include "shiba/core/json_models.hpp"
#include "shiba/core/paths.hpp"

namespace shiba::core {

StoreContext::StoreContext(std::filesystem::path userDataDir, EventBus* bus)
    : identity_(std::move(userDataDir)), bus_(bus) {}

bool StoreContext::open(std::string* error) {
  const auto root = identity_.identityRoot();
  Database::Options options;
  options.bus = bus_;
  auto result = openIdentityDatabase(root, {}, options);
  std::lock_guard<std::mutex> lk(mutex_);
  lastImport_ = result.import;
  if (!result.db) {
    db_.reset();
    if (error) *error = result.error;
    return false;
  }
  db_ = std::move(result.db);
  dbRoot_ = root;
  return true;
}

std::shared_ptr<Database> StoreContext::db() const {
  std::lock_guard<std::mutex> lk(mutex_);
  return db_;
}

std::optional<ImportReport> StoreContext::lastImport() const {
  std::lock_guard<std::mutex> lk(mutex_);
  return lastImport_;
}

bool StoreContext::setIdentity(AuthMode mode, const std::optional<std::string>& userId, bool skipLogin,
                               std::string* error) {
  const AuthState state = identity_.setIdentity(mode, userId, skipLogin);
  const auto root = identityRootFor(identity_.userDataDir(), state);
  {
    std::lock_guard<std::mutex> lk(mutex_);
    if (!db_ || root != dbRoot_) {
      Database::Options options;
      options.bus = bus_;
      auto result = openIdentityDatabase(root, {}, options);
      lastImport_ = result.import;
      if (!result.db) {
        if (error) *error = result.error;
        return false;
      }
      db_ = std::move(result.db);
      dbRoot_ = root;
    }
  }
  EventBus& bus = bus_ ? *bus_ : EventBus::instance();
  bus.publish(topics::kIdentityChanged, nlohmann::json(state));
  return true;
}

std::filesystem::path StoreContext::dataDir() { return dataDirOf(identityRoot()); }
std::filesystem::path StoreContext::imagesDir() { return imagesDirOf(identityRoot()); }
std::filesystem::path StoreContext::attachmentsDir() { return attachmentsDirOf(identityRoot()); }

bool StoreContext::isGuestDataAvailable() {
  const AuthState s = identity_.getAuthState();
  return s.mode == AuthMode::Guest && !s.guestDataClaimedBy;
}

std::optional<DataBundle> StoreContext::buildGuestBundle(std::string* error) {
  const auto guestRoot = identity_.userDataDir();
  std::shared_ptr<Database> guest;
  {
    std::lock_guard<std::mutex> lk(mutex_);
    if (db_ && dbRoot_ == guestRoot) guest = db_;
  }
  if (!guest) {
    Database::Options options;
    options.publishEvents = false;
    auto result = openIdentityDatabase(guestRoot, {}, options);
    if (!result.db) {
      if (error) *error = result.error;
      return std::nullopt;
    }
    guest = result.db;
  }
  return buildBundle(*guest);
}

bool StoreContext::adoptGuestData(const std::string& userId, const DataBundle& guestBundle, std::string* error) {
  auto active = db();
  if (!active) {
    if (error) *error = "no database open";
    return false;
  }
  if (!restoreSyncedBundle(*active, identityRoot(), toPartial(guestBundle), error)) return false;
  identity_.claimGuestData(userId);
  return true;
}

}  // namespace shiba::core
