// Small form pieces the to-do and notes screens share, styled from their CSS:
// a configurable text input (bordered / borderless), a native-<select> lookalike,
// the red "Delete" ghost button, rotated chevrons, a hit-tested box button, and
// date / datetime-local fields with a calendar popup.
#pragma once

#include <imgui.h>

#include <optional>
#include <string>
#include <vector>

#include "shiba/core/models.hpp"
#include "shiba/ui/icons.hpp"

namespace shiba::ui::rich {

struct InputStyle {
  float fontSize = 14.0f;  // font: inherit (body 14px)
  int weight = 400;
  float lineHeight = 1.5f;
  ImVec2 padding = ImVec2(10.0f, 7.0f);
  float width = 0.0f;       // 0: all available
  float rounding = 10.0f;   // --radius-md (controls)
  bool border = true;       // 1px --border, --accent while focused
  ImU32 borderColor = 0;    // 0: --border (fixed colour when set, e.g. --accent)
  bool focusOutline = true; // outline: 2px accent 40%
  bool transparent = false; // background: transparent
  ImU32 background = 0;     // 0: --input-bg (sunken glass)
  ImU32 textColor = 0;      // 0: --text-primary
  const char* placeholder = nullptr;
  bool multiline = false;
  float height = 0.0f;      // multiline height (0 = 3 lines)
  bool wordWrap = true;     // multiline only
  ImGuiInputTextFlags flags = 0;
  bool autoFocus = false;   // focus on the first frame it is drawn (autoFocus attribute)
  bool caretToEnd = false;  // with autoFocus: caret at the end, nothing selected
};

struct InputResult {
  bool changed = false;
  bool submitted = false;    // Enter pressed while focused (single line)
  bool deactivated = false;  // lost focus this frame (blur)
  bool active = false;
  bool escaped = false;      // Escape pressed while focused
};

InputResult input(const char* id, std::string* value, const InputStyle& style = {});
// Height of a single-line input with this style.
float inputHeight(const InputStyle& style);

// A native <select>: bordered box with the current label and a chevron; the
// option list opens as a panel below. Returns true when the choice changed.
struct SelectStyle {
  float fontSize = 12.5f;
  int weight = 550;
  ImVec2 padding = ImVec2(10.0f, 7.0f);
  float width = 0.0f;  // 0: fit the longest option
};
bool nativeSelect(const char* id, int* current, const std::vector<std::string>& items, const SelectStyle& style = {});
float nativeSelectWidth(const std::vector<std::string>& items, const SelectStyle& style = {});

// <Button variant="ghost" style={{ color: 'var(--danger)' }}>
bool ghostDangerButton(const char* label);
float ghostDangerButtonWidth(const char* label);

// ChevronDown rotated by `degrees` (CSS rotate) around its centre.
void drawChevron(ImDrawList* dl, ImVec2 topLeft, float size, ImU32 color, float degrees);

// An invisible button over [min, max] that reports hover; draws nothing.
struct BoxState {
  bool hovered = false;
  bool held = false;
  bool clicked = false;
  bool doubleClicked = false;
};
BoxState boxButton(const char* id, ImVec2 min, ImVec2 max);

// A text line with a line-through (text-decoration: line-through).
void drawStrike(ImDrawList* dl, ImVec2 topLeft, float width, float fontSize, float lineHeight, ImU32 color);

// <input type="datetime-local"> / <input type="date">: shows the value in the
// en-US Chrome format with a calendar icon; a click opens a month picker.
// Returns true when the value changed.
bool dateTimeField(const char* id, std::optional<TimeMs>* value, bool withTime, const InputStyle& style = {});

// toLocaleString(undefined, { month: 'short', day: 'numeric', hour: 'numeric', minute: '2-digit' })
std::string formatShortDateTime(TimeMs ms);
// toLocaleDateString(undefined, { month: 'short', day: 'numeric' })
std::string formatShortDate(TimeMs ms);
// toLocaleDateString(): "12/8/2026"
std::string formatNumericDate(TimeMs ms);

// ui::beginModal only closes its ImGui popup when it is called with *open ==
// false (or on Escape / backdrop / x). A modal that stops being drawn while its
// popup is still open keeps blocking all hovering, so every close path that
// stops drawing a modal calls this in the same frame. `title`/`id` as given to
// beginModal.
void ensureModalClosed(const std::string& title, const char* id = nullptr);
// confirmDialog() that always leaves no popup behind once answered.
enum class Confirm { None, Confirmed, Cancelled };
Confirm confirm(const std::string& title, const std::string& description, bool* open,
                const std::string& confirmLabel = "Delete", bool danger = true);

// Utilities: text with uppercase ASCII letters (text-transform: uppercase).
std::string upperAscii(const std::string& s);

}  // namespace shiba::ui::rich
