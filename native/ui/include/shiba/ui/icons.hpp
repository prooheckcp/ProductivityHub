// Icons and images. The icon set is components/icons.tsx, converted to SVG
// (native/ui/tools/convert_assets.mjs) and rasterised with nanosvg at the exact
// device-pixel size it is drawn at. Images are the PNGs from
// src/renderer/src/assets, copied to native/assets/images.
#pragma once

#include <imgui.h>

#include <memory>
#include <string>
#include <string_view>

namespace shiba::ui {

// Same names as the React components (HomeIcon -> IconId::Home), same order.
enum class IconId {
  Home, Timer, Checklist, Plus, Settings, Check, Gamepad, Repeat, Play, Pause, Pin, Close, Image, Chart,
  Trophy, Paw, SakuraFlower, Code, Globe, Chat, Palette, Wrench, Tag, ChevronDown, Lock, Calendar, Filter,
  BeachBall, Bubble, Snowflake, Sun, Tree, Leaf, Gift, Search, Alarm, Restart, Apps, ArrowLeft, Eye, Wave,
  Note, Table, File, Trash, Grip, Music, Folder, Draw, Paperclip, Sidebar, User, LogOut, EyeOff,
  Leaderboard, Google, GitHub, Hourglass,
  Count
};

// The SVG's `currentColor` is `color`. Icons with fixed colours of their own
// (Google, BeachBall, Leaf's highlight) keep them.
// Inline item at the cursor, `size` x `size` CSS px.
void icon(IconId id, float size, ImU32 color);
// Draws at an absolute position (top-left), for custom widgets.
void drawIcon(ImDrawList* dl, IconId id, ImVec2 pos, float size, ImU32 color);

// ---- Textures and images -----------------------------------------------------------

// An RGBA texture owned by the UI. Uploaded by the renderer backend on first
// use; the CPU copy is dropped after upload.
class Texture {
 public:
  ~Texture();
  Texture(const Texture&) = delete;
  Texture& operator=(const Texture&) = delete;
  static std::shared_ptr<Texture> fromRGBA(int width, int height, const unsigned char* rgba);
  // Decodes a PNG/JPEG/GIF/BMP file; nullptr on failure.
  static std::shared_ptr<Texture> fromFile(const std::string& path);
  static std::shared_ptr<Texture> fromMemory(const unsigned char* data, size_t size);
  ImTextureRef ref() const;
  ImVec2 size() const { return ImVec2(static_cast<float>(width_), static_cast<float>(height_)); }

 private:
  Texture() = default;
  ImTextureData* data_ = nullptr;
  int width_ = 0;
  int height_ = 0;
};

enum class ImageId {
  Logo, LogoText, Doge, ShibaArtist, ShibaClock, VscodeExtensionIcon,
  Avatar1, Avatar2, Avatar3, Avatar4, Avatar5, Avatar6,
};
// Bundled image, loaded on first use. Never null after initIcons() unless the
// asset is missing.
std::shared_ptr<Texture> image(ImageId id);
// AVATAR_TEMPLATES[index] (assets/avatarTemplates.ts); out-of-range gives the first.
std::shared_ptr<Texture> avatarTemplate(int index);
// assets/langIcons.ts languageIcon(): the bundled icon for a coding language
// display name ("C++", "TypeScript"...), or nullptr.
std::shared_ptr<Texture> languageIcon(std::string_view language);

enum class ImageFit { Fill, Cover, Contain };
void drawImage(ImDrawList* dl, const Texture& tex, ImVec2 min, ImVec2 max, ImageFit fit = ImageFit::Cover,
               float rounding = 0.0f, ImU32 tint = IM_COL32_WHITE);

// Called by ui::init / once per frame by the UI root.
void initIcons(const std::string& assetsDir);
void collectTextures();  // frees textures released last frame, drops uploaded CPU copies
void shutdownIcons();
const std::string& assetsDir();

}  // namespace shiba::ui
