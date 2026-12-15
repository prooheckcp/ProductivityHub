// Markdown rendering (react-markdown + remark-gfm in the Electron app) with md4c
// (GitHub dialect: tables, strikethrough, task lists, autolinks), styled from
// MarkdownField.css `.markdown-body`. The text is parsed once and laid out once
// per width into a list of draw commands; each frame only replays them.
//
//   rich::markdown("##desc", task.description, {.fontSize = 13.0f});
//
// Links open in the browser; local image paths render (through
// rich::imageTexture, so only files inside userData); remote images show their
// alt text (no network fetches from the renderer).
#pragma once

#include <imgui.h>

#include <string>

namespace shiba::ui::rich {

struct MarkdownStyle {
  float fontSize = 13.0f;         // base font size of the container
  float bodyLineHeight = 1.5f;    // body line-height (tight list items, table cells)
  float paragraphLineHeight = 1.6f;  // .markdown-body p { line-height: 1.6 }
  float width = 0.0f;             // 0: all available
};

// Draws at the cursor and reserves the space as one item (so IsItemHovered()
// and double-click checks work on the whole block). Returns the height.
float markdown(const char* id, const std::string& source, const MarkdownStyle& style = {});

// Height the source would take at `width` (uses the same layout cache).
float markdownHeight(const std::string& source, float width, const MarkdownStyle& style = {});

}  // namespace shiba::ui::rich
