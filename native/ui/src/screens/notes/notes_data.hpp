// features/notes/useNotes.ts: notes, groups and tree files cached for the UI
// thread and reloaded on topics::kNotesChanged. The actions carry the side
// effects of the main/ipc.ts handlers (achievement counters, file cleanup).
#pragma once

#include <climits>
#include <optional>
#include <string>
#include <vector>

#include "shiba/core/models.hpp"

namespace shiba::ui::notes {

struct NotesData {
  std::vector<Note> notes;
  std::vector<NoteGroup> groups;
  std::vector<NoteFile> files;
  bool loading = true;
};

const NotesData& useNotes();
const Note* findNote(const NotesData& d, const std::string& id);
const NoteFile* findFile(const NotesData& d, const std::string& id);

inline constexpr int kEnd = INT_MAX;  // END = Number.MAX_SAFE_INTEGER

// notes:create -> recordNoteCreated + recordCellsCreated(blocks)
std::optional<Note> createNote(const NoteFormInput& input);
// notes:update -> recordCellsCreated(new - old) + delete files of removed image/pdf blocks
std::optional<Note> updateNote(const std::string& id, const NoteFormInput& patch);
// notes:delete -> delete the note's block files and its nested tree files
void removeNote(const std::string& id);
void moveNote(const std::string& id, const std::optional<std::string>& groupId, int order);

std::optional<NoteGroup> createGroup(const NoteGroupFormInput& input);
void updateGroup(const std::string& id, const NoteGroupFormInput& patch);
void removeGroup(const std::string& id);

std::optional<NoteFile> createFile(const NoteFileFormInput& input);
void renameFile(const std::string& id, const std::string& name);
// notes:files:delete -> delete the file on disk (image or attachment)
void removeFile(const std::string& id);
void moveFile(const std::string& id, const std::optional<std::string>& groupId,
              const std::optional<std::string>& parentNoteId, int order);

// NoteList uploadInto(): copy picked files into the identity folder and add
// them to the tree under `groupId` / `parentNoteId`.
void uploadInto(const std::vector<std::string>& picked, const std::optional<std::string>& groupId,
                const std::optional<std::string>& parentNoteId);

}  // namespace shiba::ui::notes
