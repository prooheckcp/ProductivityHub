// OS secret storage. Replaces Electron safeStorage (googleCalendar.ts,
// wakatimeImport.ts) and holds the Supabase session.
//  mac: Keychain generic password (service, account = key).
//  win: Credential Manager generic credential "<service>/<key>"; values over
//       the 2560-byte blob limit are split across "<service>/<key>#2", "#3", ...
//  linux: libsecret, schema "com.shibatracker.app.Secret" {service, key}.
#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace shiba::platform {

inline constexpr std::string_view kSecretService = "com.shibatracker.app";

// Tests must pass their own service, e.g. "com.shibatracker.app.test".
bool setSecret(std::string_view key, std::string_view value,
               std::string_view service = kSecretService);
// nullopt when missing or the store is unavailable.
std::optional<std::string> getSecret(std::string_view key,
                                     std::string_view service = kSecretService);
// True when the secret is gone afterwards (including "was never there").
bool deleteSecret(std::string_view key, std::string_view service = kSecretService);
// Whether a secret store is reachable (TS safeStorage.isEncryptionAvailable()).
bool secretsAvailable();

}  // namespace shiba::platform
