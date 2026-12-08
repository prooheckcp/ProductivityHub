#include "shiba/ui/services.hpp"

namespace shiba::ui {

Services& services() {
  static Services s;
  return s;
}

}  // namespace shiba::ui
