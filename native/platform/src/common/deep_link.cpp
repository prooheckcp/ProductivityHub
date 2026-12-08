#include <shiba/platform/url_scheme.hpp>

namespace shiba::platform {

bool isDeepLink(std::string_view url) {
  // TS: url.startsWith(`${AUTH_PROTOCOL}://`)
  return url.size() >= kUrlScheme.size() + 3 && url.substr(0, kUrlScheme.size()) == kUrlScheme &&
         url.substr(kUrlScheme.size(), 3) == "://";
}

std::optional<std::string> findDeepLink(const std::vector<std::string>& args) {
  for (const auto& a : args) {
    if (isDeepLink(a)) return a;
  }
  return std::nullopt;
}

bool singleInstanceAcquire(const std::vector<std::string>& args, SingleInstance::ArgsHandler onSecondInstanceArgs) {
  // Lives for the whole process: the lock must stay held until exit.
  static SingleInstance instance;
  return instance.acquire(args, std::move(onSecondInstanceArgs));
}

}  // namespace shiba::platform
