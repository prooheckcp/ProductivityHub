// Small building blocks for the reskin (native/DESIGN.md "Recipes"): section
// headers, small-caps labels, chips, badges, stat tiles, list rows, dividers.
// They only use tokens(), so every screen gets the same look.
#pragma once

#include <imgui.h>

#include <functional>
#include <optional>
#include <string>

#include "shiba/ui/icons.hpp"

namespace shiba::ui {

// Section title (type.heading) with optional muted meta text after it and
// right-aligned actions; 12px space below.
void sectionHeader(const std::string& title, const std::string& meta = {}, const std::function<void()>& actions = nullptr);
// Small-caps label (type.label: 11/600, +0.66px, uppercase, tertiary); 8px below.
void sectionLabel(const std::string& label);
// 1px hairline across the available width with `margin` above and below.
void divider(float margin = 12.0f);

enum class Tone { Neutral, Accent, Success, Warning, Danger };

// Rounded pill, 26px high: neutral fill, accent-soft when selected. Returns true when clicked.
bool chip(const char* id, const std::string& label, bool selected = false, std::optional<IconId> icon = std::nullopt);
// Width chip() will take (the label is 600 weight when selected, so pass the same flag).
float chipWidth(const std::string& label, bool selected = false, bool hasIcon = false);
// Static badge, 20px high, 11.5/600: tinted background with tone-coloured text.
void badge(const std::string& label, Tone tone = Tone::Neutral);
// Width badge() will take (for right-aligning).
float badgeWidth(const std::string& label);

// Glass stat tile: optional icon in an accent-soft square, big tabular value
// (type.stat) and a secondary label. width 0 = all available.
void statTile(const char* id, const std::string& value, const std::string& label, std::optional<IconId> icon = std::nullopt,
              float width = 0.0f);

struct ListRowOptions {
  std::optional<IconId> icon = std::nullopt;  // leading icon in a 30px rounded square
  ImU32 iconColor = 0;                        // 0: accentText (on accentSoft)
  std::string title;
  std::string subtitle;                       // secondary line (optional)
  std::string trailing;                       // right-aligned tabular text (optional)
  bool selected = false;                      // accent-soft background
  bool chevron = false;                       // trailing chevron (navigates)
  float height = 0.0f;                        // 0: 44 with a subtitle, 36 without
};
// A hoverable row (hover pill, press feedback). Returns true when clicked.
bool listRow(const char* id, const ListRowOptions& options);

}  // namespace shiba::ui
