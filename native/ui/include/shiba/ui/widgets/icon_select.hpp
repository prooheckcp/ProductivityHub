// components/IconSelect.tsx: a dropdown whose options carry an image or emoji.
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "shiba/ui/icons.hpp"

namespace shiba::ui {

struct IconOption {
  std::string value;
  std::string label;
  std::shared_ptr<Texture> icon;  // bundled image, takes precedence over emoji
  std::string emoji;
  std::string flag = {};  // two-letter country code, takes precedence over both
};

// Returns true when the value changed. Width: all available (flex: 1).
bool iconSelect(const char* id, std::string* value, const std::vector<IconOption>& options, bool disabled = false,
                const char* placeholder = nullptr);

}  // namespace shiba::ui
