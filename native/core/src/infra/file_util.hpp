// File helpers for storage and import code (the only places core touches files).
#pragma once

#include <filesystem>
#include <optional>
#include <string>

namespace shiba::core::files {

// Whole file as bytes; std::nullopt if it cannot be opened.
std::optional<std::string> readFile(const std::filesystem::path& path);

// Writes `<path>.tmp` then renames it over `path`, creating parent folders
// (the same steps as store/jsonFile.ts writeJsonFile). Returns false on error.
bool writeFileAtomic(const std::filesystem::path& path, const std::string& content, std::string* error = nullptr);

}  // namespace shiba::core::files
