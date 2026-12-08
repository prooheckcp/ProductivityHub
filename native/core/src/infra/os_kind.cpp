// The only file in core that inspects platform macros: it reports which OS the
// binary targets so paths.cpp can pick the default <userData> location without
// any #ifdef of its own.
#include "shiba/core/paths.hpp"

namespace shiba::core {

OsKind currentOsKind() {
#if defined(_WIN32)
  return OsKind::Windows;
#elif defined(__APPLE__)
  return OsKind::MacOS;
#else
  return OsKind::Linux;
#endif
}

}  // namespace shiba::core
