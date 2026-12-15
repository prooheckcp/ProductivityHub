// Files the user attaches (task photos, project covers, note images, PDFs,
// audio): main/images.ts + main/attachments.ts, a decoded-texture cache, the
// SDL3 open-file dialog and "open externally".
//
// Safety: every read and delete goes through resolveStoredPath(), which only
// ever returns a path inside the active userData folder (SHIBA_USER_DATA_DIR in
// development). A stored absolute path that points elsewhere (a scratch copy of
// real data still names the real folder) is rebased onto the identity's own
// images/ or attachments/ folder by file name; if no such file exists it is
// treated as missing. This never reads outside userData.
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "shiba/ui/icons.hpp"

namespace shiba::ui::rich {

// True in SHIBA_SCREENSHOT mode: async work runs synchronously so one capture
// sees the final state, and nothing opens OS windows.
bool screenshotMode();

// The readable path for a stored path, or "" when it is missing or outside userData.
std::string resolveStoredPath(const std::string& stored);

// Decoded image for a stored path (decoded on a worker, large photos are
// downscaled to 2048 px). nullptr while loading or when missing. Calls
// requestRedraw() when a texture arrives; `generation()` changes too, so cached
// layouts that depend on image sizes can invalidate.
std::shared_ptr<Texture> imageTexture(const std::string& storedPath);
bool imageMissing(const std::string& storedPath);  // decoding finished without a result
int imageGeneration();

// saveImage / copyImage (main/images.ts): copy a file into <identity>/images
// under a fresh UUID name, keeping a safe lowercase extension (default .png).
std::optional<std::string> saveImageFrom(const std::string& sourcePath);
std::optional<std::string> copyImage(const std::string& storedPath);
// saveAttachment / copyAttachment (main/attachments.ts): same into <identity>/attachments
// (no default extension).
std::optional<std::string> saveAttachmentFrom(const std::string& sourcePath);
std::optional<std::string> copyAttachment(const std::string& storedPath);
// deleteImageIfExists / deleteAttachmentIfExists. Only files inside the active
// identity's images/attachments folders are ever removed.
void deleteImageIfExists(const std::string& storedPath);
void deleteAttachmentIfExists(const std::string& storedPath);

// shell.openPath(): opens the file with the OS default app.
void openExternally(const std::string& storedPath);
// Opens an http(s)/mailto link in the browser.
void openUrl(const std::string& url);

// SDL_ShowOpenFileDialog. `onPicked` runs on the UI thread with the chosen
// paths (empty when cancelled). Patterns are SDL style: "png;jpg;jpeg".
struct FileFilter {
  std::string name;
  std::string pattern;
};
void showOpenFileDialog(const std::vector<FileFilter>& filters, bool allowMany,
                        std::function<void(std::vector<std::string>)> onPicked);
// accept="image/*" / "application/pdf" / "audio/*".
const std::vector<FileFilter>& imageFilters();
const std::vector<FileFilter>& pdfFilters();
const std::vector<FileFilter>& audioFilters();

enum class FileKind { Image, Pdf, Audio, Other };
// kindForFile() by extension (the file picker gives paths, not MIME types).
FileKind kindForPath(const std::string& path);
// "photo.PNG" from "/x/y/photo.PNG".
std::string fileName(const std::string& path);

}  // namespace shiba::ui::rich
