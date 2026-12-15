// features/notes/*: NoteList, NoteEditor (+ NoteBlockView), FileViewer, noteColors.
#pragma once

#include <imgui.h>

#include <optional>
#include <string>
#include <vector>

#include "notes_data.hpp"

namespace shiba::ui::notes {

// ---- noteColors.ts
extern const std::vector<std::optional<std::string>> kNoteColors;
// colorGradient(): linear-gradient(90deg, color+55, color+18)
void drawColorGradient(ImDrawList* dl, ImVec2 min, ImVec2 max, const std::string& color, float rounding);
// The 12-swatch grid (6 columns) used by the note and group colour pickers.
// Returns true and sets *picked when a swatch is clicked.
bool colorSwatchGrid(const std::optional<std::string>& current, bool showActive, float gapPx,
                     std::optional<std::string>* picked);

// ---- NoteList
struct NoteSelection {
  enum class Type { Note, File } type = Type::Note;
  std::string id;
  bool operator==(const NoteSelection&) const = default;
};
struct NoteListOut {
  std::optional<NoteSelection> select;
  std::string deleteNote;
  std::string deleteFile;
};
NoteListOut noteList(const NotesData& data, const std::optional<NoteSelection>& selection);

// ---- NoteEditor: keyed by note id; flushes pending edits when it switches.
// Returns true when the user asked to delete the note.
bool noteEditor(const Note& note, const NotesData& data, float width);
// Saves any pending edit now (unmount flush).
void flushNoteEditor();
// Drops the open editor's pending edits (the note is being deleted).
void discardNoteEditor(const std::string& noteId);
// Debug: expand the first PDF block of the open note.
void debugExpandFirstPdf();

// ---- FileViewer: returns true when the user asked to delete the file.
bool fileViewer(const NoteFile& file, float width);

}  // namespace shiba::ui::notes
