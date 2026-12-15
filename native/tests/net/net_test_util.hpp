// Shared fixtures for Supabase-facing net tests.
#pragma once

#include <memory>
#include <string>

#include <nlohmann/json.hpp>

#include "mock_server.hpp"
#include "shiba/net/supabase.hpp"

namespace shiba::test {

inline nlohmann::json sessionResponse(const std::string& access, const std::string& refresh, int64_t expiresIn,
                                      const std::string& userId = "user-1") {
  return {{"access_token", access},
          {"token_type", "bearer"},
          {"expires_in", expiresIn},
          {"refresh_token", refresh},
          {"user", {{"id", userId}, {"email", userId + "@example.com"}}}};
}

inline std::shared_ptr<net::SupabaseClient> makeClient(MockServer& server, std::shared_ptr<net::KeyValueStore> storage,
                                                       FakeClock& clock, net::SupabaseOptions opts = {}) {
  if (!opts.now) opts.now = [&clock] { return clock(); };
  if (!opts.sleep) opts.sleep = [&clock](int64_t ms) { clock.advance(ms); };
  net::SupabaseConfig cfg{server.url(), "anon-key", "sb-test-auth-token"};
  return std::make_shared<net::SupabaseClient>(cfg, std::make_shared<net::HttpClient>(), storage, opts);
}

inline void storeSession(net::KeyValueStore& storage, net::SupabaseClient& client, const std::string& access,
                         const std::string& refresh, int64_t expiresAtSec, const std::string& userId = "user-1") {
  nlohmann::json s = sessionResponse(access, refresh, 3600, userId);
  s["expires_at"] = expiresAtSec;
  storage.setItem(client.storageKey(), s.dump());
}

}  // namespace shiba::test
