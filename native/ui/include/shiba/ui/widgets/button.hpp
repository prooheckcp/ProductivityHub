// components/Button.tsx + Button.css.
#pragma once

#include <imgui.h>

#include <optional>
#include <string_view>

#include "shiba/ui/icons.hpp"

namespace shiba::ui {

enum class ButtonVariant { Primary, Secondary, Ghost, Danger };  // default 'secondary'

struct ButtonOptions {
  ButtonVariant variant = ButtonVariant::Secondary;
  std::optional<IconId> icon = std::nullopt;  // leading icon, gap 6px
  float iconSize = 15.0f;
  bool disabled = false;
  float width = 0.0f;          // 0: fit content
  const char* tooltip = nullptr;  // the `title` attribute
};

// `label` may carry an ImGui id suffix ("Save##timer"). Returns true when clicked.
bool button(std::string_view label, const ButtonOptions& options = {});
// The size button() will take, for right-aligning rows of buttons.
ImVec2 buttonSize(std::string_view label, const ButtonOptions& options = {});

// A square icon-only button (the app's many 26-34px icon buttons): transparent,
// surface-hover on hover, rounded.
struct IconButtonOptions {
  float size = 30.0f;        // box height (and width unless `width` is set)
  float width = 0.0f;
  float iconSize = 16.0f;
  float rounding = 8.0f;
  ImU32 color = 0;           // 0: --text-secondary, --text-primary on hover
  ImU32 hoverBg = 0;         // 0: --surface-hover
  bool bordered = false;     // surface background + border + shadow-sm (AppLayout floating pills)
  const char* tooltip = nullptr;
};
bool iconButton(const char* id, IconId icon, const IconButtonOptions& options = {});

}  // namespace shiba::ui
