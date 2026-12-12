// CSS-styled controls the account screens share: inputs whose padding, radius,
// colours and focus ring come straight from LoginScreen.css, WelcomeScreen.css,
// AccountSettings.css and WakaTimeImportCard.css (the kit's textInput() is the
// .form-field style), a plain bordered button, and a native-select stand-in.
#pragma once

#include <imgui.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "shiba/ui/icons.hpp"

namespace shiba::ui::accounts {

struct InputStyle {
  const char* placeholder = nullptr;
  bool password = false;
  float width = 0.0f;       // 0: all available
  float fontSize = 14.0f;
  int fontWeight = 400;
  float lineHeight = 1.2f;  // inputs use line-height: normal
  ImVec2 padding = ImVec2(12.0f, 10.0f);
  float radius = 6.0f;
  ImU32 background = 0;     // 0: inputBg (sunken glass)
  ImU32 border = 0;         // 0: inputBorder (inputBorderHover on hover)
  ImU32 focusBorder = 0;    // 0: accentText 70%
  ImU32 focusRing = 0;      // 3px ring outside while focused; 0 = tokens().focusRing
  ImU32 textColor = 0;      // 0: textPrimary
  ImU32 placeholderColor = 0;  // 0: textTertiary
  float rightPad = 0.0f;    // extra right padding (password reveal button)
  int maxLength = 0;        // codepoints; 0 = unlimited
  bool autoFocus = false;
};
// Returns true when the text changed. *submitted (optional) is set when Enter
// was pressed in it.
bool styledInput(const char* id, std::string* value, const InputStyle& style, bool* submitted = nullptr);
float styledInputHeight(const InputStyle& style);

// A bordered surface button (Settings' font picker, welcome language cards,
// login socials...). Draws nothing itself; returns the interaction so callers
// paint their own CSS.
struct BoxState {
  bool hovered = false;
  bool held = false;
  bool clicked = false;
};
BoxState boxButton(const char* id, ImVec2 size, bool disabled = false);

// A native <select> lookalike: bordered box, chevron, dropdown list.
struct SelectStyle {
  float width = 0.0f;  // 0: all available
  float fontSize = 13.0f;
  ImVec2 padding = ImVec2(12.0f, 8.0f);
  float radius = 0.0f;   // 0: radiusMd
  ImU32 background = 0;  // 0: inputBg (sunken glass)
  ImU32 hoverBackground = 0;  // 0: no change
  ImU32 border = 0;
};
struct SelectOption {
  std::string value;
  std::string label;
  std::string flag = {};  // two-letter country code: its flag goes before the label
};
bool nativeSelect(const char* id, std::string* value, const std::vector<SelectOption>& options, const SelectStyle& style);

// fillRoundedGradient() that honours the colours' alpha (the kit's version keeps
// the shape's opaque alpha): CSS linear-gradient(<angleDeg>, from, to) with
// translucent stops, or a gradient faded by `opacity`.
void fillGradient(ImDrawList* dl, ImVec2 min, ImVec2 max, float rounding, float angleDeg, ImU32 from, ImU32 to);

// Rounded clip for arbitrary drawing (overflow: hidden with border-radius): take a
// mark, draw, then clip everything drawn since the mark to a rounded rectangle.
// Geometry is re-tessellated on the CPU, so it works over any background (glass)
// where painting the corners over with a solid colour would not.
struct ClipMark {
  int cmd = -1;
  unsigned elemCount = 0;
  int vtx = 0, idx = 0;
  unsigned vtxCurrentIdx = 0;
  ImDrawCmdHeader header{};
};
ClipMark clipMark(ImDrawList* dl);
void clipToRoundedRect(ImDrawList* dl, const ClipMark& mark, ImVec2 min, ImVec2 max, float rounding);

// Count UTF-8 codepoints / cut to n codepoints.
size_t utf8Length(const std::string& s);
void utf8Truncate(std::string* s, size_t n);
std::string trim(const std::string& s);

}  // namespace shiba::ui::accounts
