// Process memory housekeeping.
#pragma once

namespace shiba::platform {

// Hands free heap pages back to the OS after a one-off burst of allocations
// (e.g. the first read of a large table), so the process footprint drops back
// instead of staying at its peak. Cheap enough to call after big loads, not
// meant for every frame. Thread-safe.
//  mac: malloc_zone_pressure_relief(nullptr, 0).
//  linux: malloc_trim(0) with glibc, nothing otherwise.
//  win: HeapCompact on the process heap.
void releaseFreeMemory();

}  // namespace shiba::platform
