// features/stats/AppIcon.tsx + appIconCache.ts + categoryIcons.tsx.
#pragma once

#include <imgui.h>

#include <memory>
#include <string>

#include "shiba/core/models.hpp"
#include "shiba/ui/icons.hpp"

namespace shiba::ui::stats {

// getCategoryIcon(): the icon a category's filter pill (and an app without an
// icon of its own) shows.
IconId categoryIcon(const std::string& category);

// The cached icon texture for an app path, or null (no path, not resolvable, or
// still loading). The first call starts the extraction on a worker thread;
// failures are retried after a minute, like appIconCache.ts.
std::shared_ptr<Texture> appIconTexture(const Opt<std::string>& path);

// AppIcon: the app's icon (radius 4, contain), else the category icon at 65%
// on a sunken tile. Drawn at an absolute position / laid out at the cursor.
void drawAppIcon(ImDrawList* dl, ImVec2 pos, const Opt<std::string>& path, const Opt<std::string>& category,
                 float size = 18.0f);
void appIcon(const Opt<std::string>& path, const Opt<std::string>& category, float size = 18.0f);

}  // namespace shiba::ui::stats
