#include "shiba/platform/memory.hpp"

#include <windows.h>

namespace shiba::platform {

void releaseFreeMemory() { HeapCompact(GetProcessHeap(), 0); }

}  // namespace shiba::platform
