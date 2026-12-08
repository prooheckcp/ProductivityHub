// The app's handle on "the active identity's data": auth.json (Identity) plus
// the open Database for that identity's folder. The app creates one of these at
// startup and passes it around (it is not a global).
//
//   StoreContext ctx(*resolveUserDataDir());
//   if (!ctx.open(&err)) { ... }          // imports legacy JSON on first open
//   auto db = ctx.db();                   // std::shared_ptr<Database>
//   listTimers(*db);
//
// Hold the shared_ptr only for the duration of an operation: after an identity
// switch db() returns the new database, while work already in flight finishes
// safely on the old one.
//
// setIdentity() switches auth.json and the database, then publishes
// topics::kIdentityChanged (payload: the new AuthState as JSON).
// Thread-safe.
#pragma once

#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>

#include "shiba/core/database.hpp"
#include "shiba/core/identity.hpp"
#include "shiba/core/importer.hpp"
#include "shiba/core/models.hpp"

namespace shiba::core {

class EventBus;

class StoreContext {
 public:
  // bus: where kIdentityChanged and the databases' change topics are published
  // (nullptr = EventBus::instance()).
  explicit StoreContext(std::filesystem::path userDataDir, EventBus* bus = nullptr);

  const std::filesystem::path& userDataDir() const { return identity_.userDataDir(); }
  Identity& identity() { return identity_; }

  // Opens the active identity's database (importing its JSON files the first
  // time). Returns false and sets *error on failure; db() is then null.
  bool open(std::string* error = nullptr);
  std::shared_ptr<Database> db() const;
  // The import report from the last open/switch, when an import ran.
  std::optional<ImportReport> lastImport() const;

  AuthState getAuthState() { return identity_.getAuthState(); }
  // Writes auth.json, opens the new identity's database and publishes
  // kIdentityChanged. On failure the previous database stays open and false is
  // returned (auth.json has already changed, as in the TypeScript app).
  bool setIdentity(AuthMode mode, const std::optional<std::string>& userId, bool skipLogin = true,
                   std::string* error = nullptr);
  AuthState claimGuestData(const std::string& userId) { return identity_.claimGuestData(userId); }

  std::filesystem::path identityRoot() { return identity_.identityRoot(); }
  std::filesystem::path dataDir();
  std::filesystem::path imagesDir();
  std::filesystem::path attachmentsDir();

  // The guest pool may be adopted only from guest mode and only once per machine
  // (renderer AuthContext.completeLogin): mode == guest && guestDataClaimedBy == null.
  bool isGuestDataAvailable();
  // The guest folder's bundle (opens the guest database if it is not the active one).
  std::optional<DataBundle> buildGuestBundle(std::string* error = nullptr);
  // Adopt a guest bundle captured before switching into the active (account)
  // database, then record the claim: restoreSyncedBundle + claimGuestData.
  bool adoptGuestData(const std::string& userId, const DataBundle& guestBundle, std::string* error = nullptr);

 private:
  Identity identity_;
  EventBus* bus_;
  mutable std::mutex mutex_;
  std::shared_ptr<Database> db_;
  std::filesystem::path dbRoot_;
  std::optional<ImportReport> lastImport_;
};

}  // namespace shiba::core
