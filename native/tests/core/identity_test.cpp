// paths.hpp, identity.hpp (auth.json format) and StoreContext switching.
#include <doctest/doctest.h>

#include <map>

#include "core_data_support.hpp"
#include "shiba/core/bundle.hpp"
#include "shiba/core/identity.hpp"
#include "shiba/core/paths.hpp"
#include "shiba/core/stores/store_context.hpp"
#include "shiba/core/stores/timers.hpp"

using namespace shiba;
using namespace shiba::core;
namespace fs = std::filesystem;

namespace {
EnvLookup fakeEnv(std::map<std::string, std::string> vars) {
  return [vars](const char* name) -> std::optional<std::string> {
    auto it = vars.find(name);
    if (it == vars.end() || it->second.empty()) return std::nullopt;
    return it->second;
  };
}
}  // namespace

TEST_CASE("paths: userData per OS and the SHIBA_USER_DATA_DIR override") {
  auto env = fakeEnv({{"HOME", "/Users/x"}, {"APPDATA", "C:/Users/x/AppData/Roaming"}});
  CHECK(resolveUserDataDir(OsKind::MacOS, env) == fs::path("/Users/x/Library/Application Support/productivityhub"));
  CHECK(resolveUserDataDir(OsKind::Windows, env) == fs::path("C:/Users/x/AppData/Roaming/productivityhub"));
  CHECK(resolveUserDataDir(OsKind::Linux, env) == fs::path("/Users/x/.config/productivityhub"));
  CHECK(resolveUserDataDir(OsKind::Linux, fakeEnv({{"HOME", "/h"}, {"XDG_CONFIG_HOME", "/xdg"}})) ==
        fs::path("/xdg/productivityhub"));
  CHECK(resolveUserDataDir(OsKind::MacOS, fakeEnv({{"HOME", "/h"}, {"SHIBA_USER_DATA_DIR", "/scratch"}})) ==
        fs::path("/scratch"));
  CHECK_FALSE(resolveUserDataDir(OsKind::Windows, fakeEnv({})).has_value());

  AuthState guest;
  AuthState account{AuthMode::Account, "u1", true, std::nullopt};
  AuthState accountNoId{AuthMode::Account, std::nullopt, true, std::nullopt};
  CHECK(identityRootFor("/ud", guest) == fs::path("/ud"));
  CHECK(identityRootFor("/ud", account) == fs::path("/ud/accounts/u1"));
  CHECK(identityRootFor("/ud", accountNoId) == fs::path("/ud"));
  CHECK(databasePathOf("/ud/accounts/u1") == fs::path("/ud/accounts/u1/data/shiba.db"));
}

TEST_CASE("identity: auth.json is read and written exactly like store/identity.ts") {
  test::ScratchDir dir("identity");
  {
    Identity id(dir.path);
    auto s = id.getAuthState();  // no file: DEFAULT_STATE
    CHECK((s.mode == AuthMode::Guest));
    CHECK_FALSE(fs::exists(authFilePath(dir.path)));
    id.setIdentity(AuthMode::Account, "c8673a9a", true);
    CHECK(test::readText(authFilePath(dir.path)) ==
          "{\n  \"mode\": \"account\",\n  \"userId\": \"c8673a9a\",\n  \"skipLogin\": true,\n  \"guestDataClaimedBy\": null\n}");
    // Guest always clears the user id; the claim survives.
    id.claimGuestData("c8673a9a");
    id.claimGuestData("someone-else");  // first writer wins
    auto g = id.setIdentity(AuthMode::Guest, "ignored", false);
    CHECK_FALSE(g.userId.has_value());
    CHECK(g.guestDataClaimedBy == "c8673a9a");
    CHECK(id.identityRoot() == dir.path);
  }
  // Unknown keys survive claimGuestData but not setIdentity; partial files get defaults.
  test::writeText(authFilePath(dir.path), R"({"mode":"account","userId":"u2","futureFlag":7})");
  Identity id(dir.path);
  auto s = id.getAuthState();
  CHECK((s.mode == AuthMode::Account));
  CHECK_FALSE(s.skipLogin);
  CHECK(id.identityRoot() == dir.path / "accounts" / "u2");
  id.claimGuestData("u2");
  CHECK(test::readText(authFilePath(dir.path)) ==
        "{\n  \"mode\": \"account\",\n  \"userId\": \"u2\",\n  \"skipLogin\": false,\n  \"guestDataClaimedBy\": \"u2\",\n  \"futureFlag\": 7\n}");
  id.setIdentity(AuthMode::Account, "u2", true);
  CHECK(test::readText(authFilePath(dir.path)).find("futureFlag") == std::string::npos);
  // Garbage falls back to the default state.
  test::writeText(authFilePath(dir.path), "{not json");
  id.reload();
  CHECK((id.getAuthState().mode == AuthMode::Guest));
}

TEST_CASE("store context: open, switch identity, adopt guest data") {
  test::ScratchDir dir("context");
  StoreContext ctx(dir.path);
  REQUIRE(ctx.open());
  CHECK(fs::exists(dir.path / "data" / "shiba.db"));
  createTimer(*ctx.db(), {"guest timer", "", std::nullopt});
  CHECK(ctx.isGuestDataAvailable());

  auto guestBundle = ctx.buildGuestBundle();
  REQUIRE(guestBundle);
  CHECK(guestBundle->timers.size() == 1);

  test::EventCapture changed(topics::kIdentityChanged);
  REQUIRE(ctx.setIdentity(AuthMode::Account, "acc1"));
  CHECK(changed.count() == 1);
  CHECK(changed.payloads[0]["userId"] == "acc1");
  CHECK(ctx.db()->path() == dir.path / "accounts" / "acc1" / "data" / "shiba.db");
  CHECK(listTimers(*ctx.db()).empty());
  CHECK_FALSE(ctx.isGuestDataAvailable());  // only offered from guest mode

  REQUIRE(ctx.adoptGuestData("acc1", *guestBundle));
  CHECK(listTimers(*ctx.db()).size() == 1);
  CHECK(ctx.getAuthState().guestDataClaimedBy == "acc1");
  CHECK(fs::exists(dir.path / "accounts" / "acc1" / "backups"));  // pre-restore backup

  REQUIRE(ctx.setIdentity(AuthMode::Guest, std::nullopt, false));
  CHECK(ctx.db()->path() == dir.path / "data" / "shiba.db");
  CHECK_FALSE(ctx.isGuestDataAvailable());  // claimed
}
