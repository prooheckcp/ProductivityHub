#include <shiba/platform/url_scheme.hpp>

#include <cstdlib>
#include <unistd.h>

#include <shiba/platform/login_item.hpp>

#include "common/platform_detail.hpp"
#include "common/unix_single_instance.hpp"

namespace shiba::platform {

bool registerUrlScheme() {
  const std::string exe = currentExecutablePath();
  if (exe.empty()) return false;
  return detail::writeUrlHandlerFiles(detail::xdgDataHome(), detail::xdgConfigHome(), exe);
}

bool installDeepLinkHandler(std::function<void(const std::string& url)>) { return false; }

struct SingleInstance::Impl {
  detail::UnixSingleInstance lock;
};

SingleInstance::SingleInstance() : impl_(std::make_unique<Impl>()) {}
SingleInstance::~SingleInstance() { release(); }

bool SingleInstance::acquire(const std::vector<std::string>& args, ArgsHandler onSecondInstance,
                             std::string_view name) {
  // $XDG_RUNTIME_DIR is per user; the temp-dir fallback is shared, so the uid
  // goes into the name there.
  std::string file(name);
  if (!std::getenv("XDG_RUNTIME_DIR")) file += "-" + std::to_string(::getuid());
  file += ".sock";
  return impl_->lock.acquire(detail::xdgRuntimeDir() / file, args, std::move(onSecondInstance));
}

void SingleInstance::release() { impl_->lock.release(); }

}  // namespace shiba::platform
