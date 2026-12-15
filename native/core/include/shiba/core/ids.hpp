// Random identifiers, the equivalent of crypto.randomUUID() in the TypeScript app.
#pragma once

#include <string>

namespace shiba::core {

// RFC 4122 version-4 UUID in lowercase canonical form, e.g.
// "35dc9050-5628-419c-9b2d-af1c0869e0c4". Thread-safe.
std::string newId();

}  // namespace shiba::core
