// Timer photos: main/images.ts (saveImage, deleteImageIfExists) plus the
// renderer's <img src={toFileUrl(path)} onError={defaultCover}>.
//
// Safety: files are only read, written or deleted inside the active
// <userData> folder (SHIBA_USER_DATA_DIR in development). A stored path that
// points elsewhere (another machine's folder after a cloud sync, or the real
// data folder seen from a scratch copy) is rebased onto <userData> by the part
// after "productivityhub/", else looked up by file name in the identity's
// images folder, and never touched as written.
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "shiba/core/models.hpp"
#include "shiba/ui/icons.hpp"

namespace shiba::ui::timers {

// The file behind a stored image path, or "" when it is not inside <userData>.
// A path recorded under another <userData> (a copied data folder) maps to ours.
std::string storedImageFile(const std::string& storedPath);
// The decoded photo for a stored image path, or nullptr when missing/undecodable.
// Cached per path; decoded on the UI thread and downscaled for display.
std::shared_ptr<Texture> userImage(const std::string& storedPath);
// userImage() or the bundled shiba-clock.png (defaultCover).
std::shared_ptr<Texture> timerCover(const Opt<std::string>& imagePath);

// saveImage(): copies `sourcePath` into <identity>/images/<uuid><ext>. Returns the new path.
std::optional<std::string> saveImageFrom(const std::string& sourcePath);
// deleteImageIfExists(): only when the path lies inside <userData>.
void deleteImageIfExists(const Opt<std::string>& path);

// The hidden <input type="file" accept="image/*">: opens the OS file dialog;
// `onPicked` runs on the UI thread with the chosen path (not called on cancel).
void pickImageFile(std::function<void(const std::string&)> onPicked);

}  // namespace shiba::ui::timers
