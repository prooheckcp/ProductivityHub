// Form controls styled per global.css (.form-field) and the feature styles the
// app reuses: text input, select, toggle switch (AlarmRow.css), segmented
// control (Calendar view switch), tabs (LoginScreen sliding pill) and tooltip.
#pragma once

#include <imgui.h>

#include <string>
#include <vector>

namespace shiba::ui {

// A 12.5px/550 secondary-colour label above its control, gap 6px.
// Call before the control; fields stack with ui::gap(14) (.form-fields gap).
void formLabel(const std::string& label);

struct TextInputOptions {
  const char* placeholder = nullptr;
  bool multiline = false;
  float height = 0.0f;        // multiline only; 0 = 3 lines
  bool password = false;
  float width = 0.0f;         // 0: all available
  float fontSize = 13.0f;     // 13/400 inside a 34px control
  int fontWeight = 400;
  ImGuiInputTextFlags flags = 0;
};
// Returns true when the text changed. IME works through SDL text input.
bool textInput(const char* id, std::string* value, const TextInputOptions& options = {});

// A plain dropdown (IconSelect look without icons). Returns true on change.
bool select(const char* id, int* current, const std::vector<std::string>& items, float width = 0.0f);

// The 40x24 switch: sunken track, accent fill when on, white knob. Returns true when toggled.
bool toggle(const char* id, bool* on);

// Segmented control: sunken track with a raised white pill that slides to the
// selection. Returns true when the selection changed.
bool segmented(const char* id, int* current, const std::vector<std::string>& items);
// Width segmented() will take for these items (for right-aligning).
float segmentedWidth(const std::vector<std::string>& items);

// Tabs: sunken track with a sliding raised pill, equal-width tabs.
bool tabs(const char* id, int* current, const std::vector<std::string>& items, float width = 0.0f);

// A small raised-glass tooltip for the last item when hovered (the `title` attribute).
void tooltip(const char* text);

}  // namespace shiba::ui
