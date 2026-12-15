#include "shiba/platform/memory.hpp"

#include <malloc/malloc.h>

namespace shiba::platform {

void releaseFreeMemory() { malloc_zone_pressure_relief(nullptr, 0); }

}  // namespace shiba::platform
