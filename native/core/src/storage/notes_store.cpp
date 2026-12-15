#include <algorithm>

#include "infra/text_util.hpp"
#include "shiba/core/events.hpp"
#include "shiba/core/ids.hpp"
#include "shiba/core/stores/notes.hpp"
#include "shiba/core/time_util.hpp"
#include "storage/rows.hpp"

namespace shiba::core {
namespace {

std::string orDefault(const std::string& raw, const char* fallback) {
  std::string t = text::jsTrim(raw);
  return t.empty() ? std::string(fallback) : t;
}

int64_t scalar(Database& db, const std::string& sql, const std::function<void(Statement&)>& binder) {
  auto st = db.prepare(sql);
  binder(st);
  st.step();
  return st.i64(0);
}

}  // namespace

std::vector<std::string> noteFilePaths(const Note& note) {
  std::vector<std::string> paths;
  for (const auto& block : note.blocks) {
    if (block.type == NoteBlockType::Image || block.type == NoteBlockType::Pdf) paths.push_back(block.path);
  }
  return paths;
}

// ---- Notes ------------------------------------------------------------------------

std::vector<Note> listNotes(Database& db) {
  std::vector<Note> out;
  db.read([&] { out = rows::selectAll<Note>(db); });
  return out;
}

std::optional<Note> createNote(Database& db, const NoteFormInput& input) {
  std::optional<Note> out;
  db.transaction([&] {
    const TimeMs now = nowMs();
    Note n;
    n.id = newId();
    n.title = orDefault(input.title, "Untitled note");
    n.color = input.color;
    n.groupId = input.groupId;
    n.order = static_cast<int>(
        scalar(db, "SELECT COUNT(*) FROM notes WHERE group_id IS ?1", [&](Statement& st) { st.bind(1, input.groupId); }));
    n.blocks = input.blocks;
    n.createdAt = now;
    n.updatedAt = now;
    rows::insert(db, n);
    out = n;
    db.notify(topics::kNotesChanged);
  });
  return out;
}

std::optional<Note> updateNote(Database& db, const Id& id, const NoteFormInput& patch) {
  std::optional<Note> out;
  db.transaction([&] {
    Note n = rows::mustFindById<Note>(db, id, "Note");
    const std::string title = text::jsTrim(patch.title);
    if (!title.empty()) n.title = title;
    n.color = patch.color;
    n.groupId = patch.groupId;
    n.blocks = patch.blocks;
    n.updatedAt = nowMs();
    rows::update(db, n);
    out = n;
    db.notify(topics::kNotesChanged);
  });
  return out;
}

std::vector<std::string> deleteNote(Database& db, const Id& id) {
  std::vector<std::string> removed;
  db.transaction([&] {
    removed.clear();
    rows::deleteById<Note>(db, id);
    auto files = rows::select<NoteFile>(db, "WHERE parent_note_id = ?1 ORDER BY seq",
                                        [&](Statement& st) { st.bind(1, id); });
    for (const auto& f : files) removed.push_back(f.path);
    if (!files.empty()) {
      auto st = db.prepare("DELETE FROM note_files WHERE parent_note_id = ?1");
      st.bind(1, id);
      st.run();
    }
    db.notify(topics::kNotesChanged);
  });
  return removed;
}

std::optional<std::vector<Note>> moveNote(Database& db, const Id& id, const std::optional<Id>& groupId, int order) {
  std::optional<std::vector<Note>> out;
  db.transaction([&] {
    auto notes = rows::selectAll<Note>(db);
    auto it = std::find_if(notes.begin(), notes.end(), [&](const Note& n) { return n.id == id; });
    if (it == notes.end()) throw NotFound("Note not found: " + id);
    it->groupId = groupId;
    it->updatedAt = nowMs();
    // Resequence the destination section: place the moved note at `order`, keep
    // the rest in their existing relative order.
    std::vector<Note*> siblings;
    for (auto& n : notes) {
      if (n.groupId == groupId && n.id != id) siblings.push_back(&n);
    }
    std::stable_sort(siblings.begin(), siblings.end(), [](const Note* a, const Note* b) { return a->order < b->order; });
    const int clamped = std::max(0, std::min(order, static_cast<int>(siblings.size())));
    siblings.insert(siblings.begin() + clamped, &*it);
    for (size_t i = 0; i < siblings.size(); ++i) {
      siblings[i]->order = static_cast<int>(i);
      rows::update(db, *siblings[i]);
    }
    out = notes;
    db.notify(topics::kNotesChanged);
  });
  return out;
}

// ---- Note groups ------------------------------------------------------------------

std::vector<NoteGroup> listNoteGroups(Database& db) {
  std::vector<NoteGroup> out;
  db.read([&] { out = rows::selectAll<NoteGroup>(db); });
  std::stable_sort(out.begin(), out.end(), [](const NoteGroup& a, const NoteGroup& b) { return a.order < b.order; });
  return out;
}

std::optional<NoteGroup> createNoteGroup(Database& db, const NoteGroupFormInput& input) {
  std::optional<NoteGroup> out;
  db.transaction([&] {
    const TimeMs now = nowMs();
    NoteGroup g;
    g.id = newId();
    g.name = orDefault(input.name, "Untitled group");
    g.color = input.color;
    g.order = static_cast<int>(rows::count<NoteGroup>(db));
    g.createdAt = now;
    g.updatedAt = now;
    rows::insert(db, g);
    out = g;
    db.notify(topics::kNotesChanged);
  });
  return out;
}

std::optional<NoteGroup> updateNoteGroup(Database& db, const Id& id, const NoteGroupFormInput& patch) {
  std::optional<NoteGroup> out;
  db.transaction([&] {
    NoteGroup g = rows::mustFindById<NoteGroup>(db, id, "Note group");
    const std::string name = text::jsTrim(patch.name);
    if (!name.empty()) g.name = name;
    g.color = patch.color;
    g.updatedAt = nowMs();
    rows::update(db, g);
    out = g;
    db.notify(topics::kNotesChanged);
  });
  return out;
}

bool deleteNoteGroup(Database& db, const Id& id) {
  return db.transaction([&] {
    rows::deleteById<NoteGroup>(db, id);
    auto notes = rows::select<Note>(db, "WHERE group_id = ?1 ORDER BY seq", [&](Statement& st) { st.bind(1, id); });
    for (auto& n : notes) {
      n.groupId.reset();
      n.updatedAt = nowMs();
      rows::update(db, n);
    }
    // Only loose files carry a groupId; files under notes follow their note.
    auto files = rows::select<NoteFile>(db, "WHERE parent_note_id IS NULL AND group_id = ?1 ORDER BY seq",
                                        [&](Statement& st) { st.bind(1, id); });
    for (auto& f : files) {
      f.groupId.reset();
      f.updatedAt = nowMs();
      rows::update(db, f);
    }
    db.notify(topics::kNotesChanged);
  });
}

// ---- Note files -------------------------------------------------------------------

std::vector<NoteFile> listNoteFiles(Database& db) {
  std::vector<NoteFile> out;
  db.read([&] { out = rows::selectAll<NoteFile>(db); });
  return out;
}

std::optional<NoteFile> createNoteFile(Database& db, const NoteFileFormInput& input) {
  std::optional<NoteFile> out;
  db.transaction([&] {
    const TimeMs now = nowMs();
    NoteFile f;
    f.id = newId();
    f.name = orDefault(input.name, "Untitled file");
    f.path = input.path;
    f.kind = input.kind;
    f.groupId = input.groupId;
    f.parentNoteId = input.parentNoteId;
    f.order = static_cast<int>(scalar(db, "SELECT COUNT(*) FROM note_files WHERE parent_note_id IS ?1 AND group_id IS ?2",
                                      [&](Statement& st) { st.bind(1, input.parentNoteId).bind(2, input.groupId); }));
    f.createdAt = now;
    f.updatedAt = now;
    rows::insert(db, f);
    out = f;
    db.notify(topics::kNotesChanged);
  });
  return out;
}

std::optional<NoteFile> updateNoteFile(Database& db, const Id& id, const std::string& name) {
  std::optional<NoteFile> out;
  db.transaction([&] {
    NoteFile f = rows::mustFindById<NoteFile>(db, id, "Note file");
    const std::string trimmed = text::jsTrim(name);
    if (!trimmed.empty()) f.name = trimmed;
    f.updatedAt = nowMs();
    rows::update(db, f);
    out = f;
    db.notify(topics::kNotesChanged);
  });
  return out;
}

std::optional<DeletedNoteFile> deleteNoteFile(Database& db, const Id& id) {
  std::optional<DeletedNoteFile> out;
  db.transaction([&] {
    auto f = rows::findById<NoteFile>(db, id);
    if (!f) return;
    rows::deleteById<NoteFile>(db, id);
    out = DeletedNoteFile{f->path, f->kind};
    db.notify(topics::kNotesChanged);
  });
  return out;
}

bool detachNoteFile(Database& db, const Id& id) {
  return db.transaction([&] {
    rows::deleteById<NoteFile>(db, id);
    db.notify(topics::kNotesChanged);
  });
}

std::optional<std::vector<NoteFile>> moveNoteFile(Database& db, const Id& id, const NoteFileTarget& target,
                                                  int order) {
  std::optional<std::vector<NoteFile>> out;
  db.transaction([&] {
    auto files = rows::selectAll<NoteFile>(db);
    auto it = std::find_if(files.begin(), files.end(), [&](const NoteFile& f) { return f.id == id; });
    if (it == files.end()) throw NotFound("Note file not found: " + id);
    it->groupId = target.groupId;
    it->parentNoteId = target.parentNoteId;
    it->updatedAt = nowMs();
    std::vector<NoteFile*> siblings;
    for (auto& f : files) {
      if (f.groupId == target.groupId && f.parentNoteId == target.parentNoteId && f.id != id) siblings.push_back(&f);
    }
    std::stable_sort(siblings.begin(), siblings.end(),
                     [](const NoteFile* a, const NoteFile* b) { return a->order < b->order; });
    const int clamped = std::max(0, std::min(order, static_cast<int>(siblings.size())));
    siblings.insert(siblings.begin() + clamped, &*it);
    for (size_t i = 0; i < siblings.size(); ++i) {
      siblings[i]->order = static_cast<int>(i);
      rows::update(db, *siblings[i]);
    }
    out = files;
    db.notify(topics::kNotesChanged);
  });
  return out;
}

bool restoreNotesData(Database& db, const std::vector<Note>& notes, const std::vector<NoteGroup>& groups,
                      const std::vector<NoteFile>& files) {
  return db.transaction([&] {
    rows::replaceAll(db, notes);
    rows::replaceAll(db, groups);
    rows::replaceAll(db, files);
    db.notify(topics::kNotesChanged);
  });
}

}  // namespace shiba::core
