// Notes, note groups and note files (src/main/store/notes.ts). See timers.hpp
// for the conventions. Publishes topics::kNotesChanged.
//
// Caller side effects (main/ipc.ts): createNote -> recordNoteCreated() +
// recordCellsCreated(blocks.size()); updateNote -> recordCellsCreated(new - old
// block count). Deleting files on disk is also the caller's job (paths are returned).
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "shiba/core/database.hpp"
#include "shiba/core/models.hpp"

namespace shiba::core {

// All filesystem paths referenced by a note's image and pdf blocks, for cleanup.
std::vector<std::string> noteFilePaths(const Note& note);

// ---- Notes
std::vector<Note> listNotes(Database& db);
std::optional<Note> createNote(Database& db, const NoteFormInput& input);
std::optional<Note> updateNote(Database& db, const Id& id, const NoteFormInput& patch);
// Also removes files nested under the note; returns their paths.
std::vector<std::string> deleteNote(Database& db, const Id& id);
// Move into a group (nullopt = ungrouped) at a position, resequencing siblings.
// Returns every note, or nullopt if the note does not exist.
std::optional<std::vector<Note>> moveNote(Database& db, const Id& id, const std::optional<Id>& groupId, int order);

// ---- Note groups
std::vector<NoteGroup> listNoteGroups(Database& db);  // sorted by order
std::optional<NoteGroup> createNoteGroup(Database& db, const NoteGroupFormInput& input);
std::optional<NoteGroup> updateNoteGroup(Database& db, const Id& id, const NoteGroupFormInput& patch);
// Orphans its notes (and loose files) back into the ungrouped section.
bool deleteNoteGroup(Database& db, const Id& id);

// ---- Note files
std::vector<NoteFile> listNoteFiles(Database& db);
std::optional<NoteFile> createNoteFile(Database& db, const NoteFileFormInput& input);
std::optional<NoteFile> updateNoteFile(Database& db, const Id& id, const std::string& name);

struct DeletedNoteFile {
  std::string path;
  NoteFileKind kind = NoteFileKind::Other;
};
std::optional<DeletedNoteFile> deleteNoteFile(Database& db, const Id& id);
// Removes the tree record without deleting the file on disk (a block took it over).
bool detachNoteFile(Database& db, const Id& id);

struct NoteFileTarget {
  std::optional<Id> groupId;
  std::optional<Id> parentNoteId;
};
std::optional<std::vector<NoteFile>> moveNoteFile(Database& db, const Id& id, const NoteFileTarget& target,
                                                  int order);

bool restoreNotesData(Database& db, const std::vector<Note>& notes, const std::vector<NoteGroup>& groups,
                      const std::vector<NoteFile>& files);

}  // namespace shiba::core
