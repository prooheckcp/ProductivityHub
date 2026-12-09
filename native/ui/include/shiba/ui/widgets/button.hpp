// components/Button.tsx + Button.css.
#pragma once

#include <imgui.h>

#include <optional>
#include <string_view>

#include "shiba/ui/icons.hpp"

namespace shiba::ui {

// DangerGhost: a ghost button with a danger label and a dangerSoft hover pill
// (destructive actions in forms: "Delete").
enum class ButtonVariant { Primary, Secondary, Ghost, Danger, DangerGhost };  // default 'secondary'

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

// Round icon buttons (play/pause, restart, clock actions):
//   Primary:   the accent sheen fill with a soft accent glow; hover brightens, press darkens.
//   Secondary: the secondary-button look (controlBg, inner highlight, input border).
enum class RoundButtonVariant { Primary, Secondary };
struct RoundIconButtonOptions {
  RoundButtonVariant variant = RoundButtonVariant::Secondary;
  float size = 36.0f;        // diameter
  float iconSize = 16.0f;
  ImU32 iconColor = 0;       // 0: accentContrast (primary) / textPrimary (secondary)
  bool disabled = false;     // 45% and not clickable
  const char* tooltip = nullptr;
};
// Lays the button out at the cursor. Returns true when clicked.
bool roundIconButton(const char* id, IconId icon, const RoundIconButtonOptions& options = {});
// Draw-only version for a box you hit-test yourself (absolute layouts). `id`
// keys the hover/press tweens; `alpha` multiplies everything (fades, disabled).
void drawRoundButton(ImDrawList* dl, ImVec2 min, ImVec2 max, ImGuiID id, bool hovered, bool held, RoundButtonVariant variant,
                     float alpha = 1.0f);

}  // namespace shiba::ui
