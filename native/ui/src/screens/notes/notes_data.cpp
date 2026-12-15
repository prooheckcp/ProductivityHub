#include "notes_data.hpp"

#include <atomic>
#include <set>

#include "../../rich/files.hpp"
#include "shiba/core/events.hpp"
#include "shiba/core/stores/achievements.hpp"
#include "shiba/core/stores/notes.hpp"
#include "shiba/ui/app_context.hpp"

namespace shiba::ui::notes {
namespace {

std::atomic<bool> g_stale{true};
NotesData g_data;

void subscribeOnce() {
  static bool done = false;
  if (done) return;
  done = true;
  auto mark = [](const nlohmann::json&) { g_stale = true; };
  core::EventBus::instance().subscribe(core::topics::kNotesChanged, mark);
  core::EventBus::instance().subscribe(core::topics::kIdentityChanged, mark);
}

}  // namespace

const NotesData& useNotes() {
  subscribeOnce();
  if (g_stale.exchange(false)) {
    if (auto db = app().db()) {
      g_data.notes = core::listNotes(*db);
      g_data.groups = core::listNoteGroups(*db);
      g_data.files = core::listNoteFiles(*db);
    } else {
      g_data = NotesData{};
    }
    g_data.loading = false;
  }
  return g_data;
}

const Note* findNote(const NotesData& d, const std::string& id) {
  for (const auto& n : d.notes)
    if (n.id == id) return &n;
  return nullptr;
}

const NoteFile* findFile(const NotesData& d, const std::string& id) {
  for (const auto& f : d.files)
    if (f.id == id) return &f;
  return nullptr;
}

std::optional<Note> createNote(const NoteFormInput& input) {
  auto db = app().db();
  if (!db) return std::nullopt;
  auto note = core::createNote(*db, input);
  if (note) {
    core::recordNoteCreated(*db);
    core::recordCellsCreated(*db, static_cast<int64_t>(note->blocks.size()));
  }
  return note;
}

std::optional<Note> updateNote(const std::string& id, const NoteFormInput& patch) {
  auto db = app().db();
  if (!db) return std::nullopt;
  std::optional<Note> existing;
  for (const auto& n : core::listNotes(*db))
    if (n.id == id) existing = n;
  auto updated = core::updateNote(*db, id, patch);
  if (!updated) return updated;
  // Count any net-new cells (blocks) toward the note-cell achievements.
  core::recordCellsCreated(*db, static_cast<int64_t>(updated->blocks.size()) -
                                    static_cast<int64_t>(existing ? existing->blocks.size() : 0));
  // Delete files whose blocks were removed, routed by the block type they came from.
  const std::vector<std::string> next = core::noteFilePaths(*updated);
  const std::set<std::string> nextPaths(next.begin(), next.end());
  if (existing) {
    for (const auto& b : existing->blocks) {
      if (b.type == NoteBlockType::Image && !nextPaths.count(b.path)) rich::deleteImageIfExists(b.path);
      if (b.type == NoteBlockType::Pdf && !nextPaths.count(b.path)) rich::deleteAttachmentIfExists(b.path);
    }
  }
  return updated;
}

void removeNote(const std::string& id) {
  auto db = app().db();
  if (!db) return;
  std::optional<Note> note;
  for (const auto& n : core::listNotes(*db))
    if (n.id == id) note = n;
  // deleteNote also removes files nested under the note, returning their paths.
  const std::vector<std::string> childPaths = core::deleteNote(*db, id);
  if (note) {
    for (const auto& b : note->blocks) {
      if (b.type == NoteBlockType::Image) rich::deleteImageIfExists(b.path);
      if (b.type == NoteBlockType::Pdf) rich::deleteAttachmentIfExists(b.path);
    }
  }
  // Child files may be images or other kinds; both deleters only touch their own folder.
  for (const auto& p : childPaths) {
    rich::deleteImageIfExists(p);
    rich::deleteAttachmentIfExists(p);
  }
}

void moveNote(const std::string& id, const std::optional<std::string>& groupId, int order) {
  if (auto db = app().db()) core::moveNote(*db, id, groupId, order);
}

std::optional<NoteGroup> createGroup(const NoteGroupFormInput& input) {
  auto db = app().db();
  return db ? core::createNoteGroup(*db, input) : std::nullopt;
}

void updateGroup(const std::string& id, const NoteGroupFormInput& patch) {
  if (auto db = app().db()) core::updateNoteGroup(*db, id, patch);
}

void removeGroup(const std::string& id) {
  if (auto db = app().db()) core::deleteNoteGroup(*db, id);
}

std::optional<NoteFile> createFile(const NoteFileFormInput& input) {
  auto db = app().db();
  return db ? core::createNoteFile(*db, input) : std::nullopt;
}

void renameFile(const std::string& id, const std::string& name) {
  if (auto db = app().db()) core::updateNoteFile(*db, id, name);
}

void removeFile(const std::string& id) {
  auto db = app().db();
  if (!db) return;
  if (auto removed = core::deleteNoteFile(*db, id)) {
    if (removed->kind == NoteFileKind::Image) rich::deleteImageIfExists(removed->path);
    else rich::deleteAttachmentIfExists(removed->path);
  }
}

void moveFile(const std::string& id, const std::optional<std::string>& groupId,
              const std::optional<std::string>& parentNoteId, int order) {
  if (auto db = app().db()) core::moveNoteFile(*db, id, core::NoteFileTarget{groupId, parentNoteId}, order);
}

void uploadInto(const std::vector<std::string>& picked, const std::optional<std::string>& groupId,
                const std::optional<std::string>& parentNoteId) {
  for (const auto& src : picked) {
    const rich::FileKind kind = rich::kindForPath(src);
    const std::optional<std::string> path =
        kind == rich::FileKind::Image ? rich::saveImageFrom(src) : rich::saveAttachmentFrom(src);
    if (!path) continue;
    NoteFileFormInput in;
    in.name = rich::fileName(src);
    in.path = *path;
    in.kind = kind == rich::FileKind::Image ? NoteFileKind::Image
              : kind == rich::FileKind::Audio ? NoteFileKind::Audio
              : kind == rich::FileKind::Pdf   ? NoteFileKind::Pdf
                                              : NoteFileKind::Other;
    in.groupId = groupId;
    in.parentNoteId = parentNoteId;
    createFile(in);
  }
}

}  // namespace shiba::ui::notes
