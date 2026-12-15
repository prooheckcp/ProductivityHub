#include <shiba/platform/secrets.hpp>

#if defined(SHIBA_HAVE_LINUX_DEPS)
#include <libsecret/secret.h>
#endif

namespace shiba::platform {

#if defined(SHIBA_HAVE_LINUX_DEPS)

namespace {

const SecretSchema* schema() {
  static const SecretSchema s = {
      "com.shibatracker.app.Secret",
      SECRET_SCHEMA_NONE,
      {
          {"service", SECRET_SCHEMA_ATTRIBUTE_STRING},
          {"key", SECRET_SCHEMA_ATTRIBUTE_STRING},
          {nullptr, SECRET_SCHEMA_ATTRIBUTE_STRING},
      },
      0, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};
  return &s;
}

}  // namespace

bool setSecret(std::string_view key, std::string_view value, std::string_view service) {
  const std::string k(key), v(value), svc(service);
  const std::string label = svc + " " + k;
  GError* error = nullptr;
  gboolean ok = secret_password_store_sync(schema(), SECRET_COLLECTION_DEFAULT, label.c_str(), v.c_str(), nullptr,
                                           &error, "service", svc.c_str(), "key", k.c_str(), nullptr);
  if (error) g_error_free(error);
  return ok;
}

std::optional<std::string> getSecret(std::string_view key, std::string_view service) {
  const std::string k(key), svc(service);
  GError* error = nullptr;
  gchar* pw = secret_password_lookup_sync(schema(), nullptr, &error, "service", svc.c_str(), "key", k.c_str(),
                                          nullptr);
  if (error) g_error_free(error);
  if (!pw) return std::nullopt;
  std::string out(pw);
  secret_password_free(pw);
  return out;
}

bool deleteSecret(std::string_view key, std::string_view service) {
  const std::string k(key), svc(service);
  GError* error = nullptr;
  secret_password_clear_sync(schema(), nullptr, &error, "service", svc.c_str(), "key", k.c_str(), nullptr);
  if (error) {
    g_error_free(error);
    return false;
  }
  return true;
}

bool secretsAvailable() {
  GError* error = nullptr;
  SecretService* service = secret_service_get_sync(SECRET_SERVICE_NONE, nullptr, &error);
  if (error) g_error_free(error);
  if (!service) return false;
  g_object_unref(service);
  return true;
}

#else  // built without libsecret: no secure store (TS: safeStorage unavailable)

bool setSecret(std::string_view, std::string_view, std::string_view) { return false; }
std::optional<std::string> getSecret(std::string_view, std::string_view) { return std::nullopt; }
bool deleteSecret(std::string_view, std::string_view) { return true; }
bool secretsAvailable() { return false; }

#endif

}  // namespace shiba::platform
