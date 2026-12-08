// features/notes/NoteList.tsx + NoteList.css, and noteColors.ts.
#include <algorithm>
#include <cctype>
#include <set>

#include "../../rich/files.hpp"
#include "../../rich/inputs.hpp"
#include "../../widgets/util.hpp"
#include "notes_parts.hpp"
#include "notes_util.hpp"

namespace shiba::ui::notes {

// ---- noteColors.ts ------------------------------------------------------------------

const std::vector<std::optional<std::string>> kNoteColors = {
    std::nullopt, "#ef9a9a", "#ffcc80", "#fff59d", "#a5d6a7", "#80cbc4",
    "#90caf9",    "#9fa8da", "#ce93d8", "#f48fb1", "#bcaaa4", "#cfd8dc",
};

void drawColorGradient(ImDrawList* dl, ImVec2 min, ImVec2 max, const std::string& color, float rounding) {
  const ImU32 c = hex(color);
  fillRoundedGradient(dl, min, max, rounding, 90.0f, setAlpha(c, 0x55 / 255.0f), setAlpha(c, 0x18 / 255.0f));
}

bool colorSwatchGrid(const std::optional<std::string>& current, bool showActive, float gapPx,
                     std::optional<std::string>* picked) {
  // grid-template-columns: repeat(6, 1fr); each swatch a 20px circle at the cell start.
  const Tokens& t = tokens();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 o = ImGui::GetCursorScreenPos();
  const float avail = ImGui::GetContentRegionAvail().x;
  const float cell = (avail - 5 * gapPx) / 6.0f;
  bool clicked = false;
  for (size_t i = 0; i < kNoteColors.size(); ++i) {
    const auto& c = kNoteColors[i];
    const ImVec2 a(o.x + (i % 6) * (cell + gapPx), o.y + (i / 6) * (20 + gapPx));
    const ImVec2 b(a.x + 20, a.y + 20);
    const ImVec2 ctr(a.x + 10, a.y + 10);
    ImGui::PushID(static_cast<int>(i));
    ImGui::SetCursorScreenPos(a);
    if (ImGui::InvisibleButton("##swatch", ImVec2(20, 20))) {
      *picked = c;
      clicked = true;
    }
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    ImGui::PopID();
    if (showActive && c == current) {
      dl->AddCircleFilled(ctr, 14, t.accent, 32);
      dl->AddCircleFilled(ctr, 12, t.surface, 32);
    }
    dl->AddCircleFilled(ctr, 10, c ? hex(*c) : t.surface, 32);
    if (!c) {
      // .note-editor__color--none::after: a 1.5px danger line at -45deg.
      dl->PushClipRect(a, b, true);
      dl->AddLine(ImVec2(a.x - 1, b.y + 1), ImVec2(b.x + 1, a.y - 1), t.danger, 1.5f);
      dl->PopClipRect();
    }
    dl->AddCircle(ctr, 10.0f, rgba(0, 0, 0, 0.12f), 32, 1.0f);
  }
  ImGui::SetCursorScreenPos(o);
  ImGui::Dummy(ImVec2(avail, 2 * 20 + gapPx));
  return clicked;
}

// ---- NoteList -----------------------------------------------------------------------

namespace {

struct Target {
  std::optional<std::string> groupId;
  std::optional<std::string> parentNoteId;
};

struct ListState {
  std::string query;
  bool addingGroup = false;
  std::string newGroupName;
  std::string editingGroupId;
  std::string editingGroupName;
  std::set<std::string> collapsed;      // localStorage 'noteGroupsCollapsed' (in memory here)
  std::set<std::string> expandedNotes;  // notes start collapsed; opening a note expands it
  std::optional<NoteSelection> lastSelection;
};
ListState g_list;

std::string lowerAscii(std::string s) {
  for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

std::string trimmed(const std::string& s) {
  const size_t a = s.find_first_not_of(" \t\r\n");
  if (a == std::string::npos) return {};
  return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

template <class T>
void sortByOrder(std::vector<const T*>& v) {
  std::stable_sort(v.begin(), v.end(), [](const T* a, const T* b) { return a->order < b->order; });
}

void beginAttach(const Target& target) {
  rich::showOpenFileDialog({}, true, [target](std::vector<std::string> picked) {
    uploadInto(picked, target.groupId, target.parentNoteId);
  });
}

constexpr float kNoteRowH = 9 + 13 * 1.5f + 2 + 11 * 1.5f + 9;  // 56
constexpr float kFileRowH = 6 + 20 + 6;                          // 32
constexpr float kHeaderH = 6 + 22 + 6;                           // 34

class ListDrawer {
 public:
  ListDrawer(const NotesData& d, const std::optional<NoteSelection>& sel, NoteListOut& out)
      : d_(d), sel_(sel), out_(out), t_(tokens()) {
    dl_ = ImGui::GetWindowDrawList();
    x0_ = ImGui::GetCursorScreenPos().x;
    y_ = ImGui::GetCursorScreenPos().y;
    w_ = ImGui::GetContentRegionAvail().x;
    searching_ = !trimmed(g_list.query).empty();
    const std::string q = lowerAscii(trimmed(g_list.query));
    for (const auto& n : d.notes)
      if (!searching_ || lowerAscii(n.title).find(q) != std::string::npos) notes_.push_back(&n);
    for (const auto& f : d.files)
      if (!searching_ || lowerAscii(f.name).find(q) != std::string::npos) files_.push_back(&f);
  }

  void draw() {
    const float top = y_;
    drawSearch();
    y_ += 4;  // .note-list gap
    if (searching_) {
      std::vector<const Note*> ns = notes_;
      std::vector<const NoteFile*> fs = files_;
      sortByOrder(ns);
      sortByOrder(fs);
      for (size_t i = 0; i < ns.size(); ++i) noteRow(*ns[i], i > 0 ? 2.0f : 0.0f);
      for (size_t i = 0; i < fs.size(); ++i) fileRow(*fs[i], false, (i > 0 || !ns.empty()) ? 2.0f : 0.0f);
      if (ns.empty() && fs.empty()) {
        drawText(dl_, ImVec2(x0_ + 8, y_ + 8), "No matches for \xE2\x80\x9C" + trimmed(g_list.query) + "\xE2\x80\x9D.",
                 TextStyle{12.0f, 400, t_.textTertiary, 1.5f});
        y_ += 18 + 16;
      }
    } else {
      for (const auto& group : d_.groups) {
        drawGroup(group);
        y_ += 4;
      }
      ungroupedHeader();
      y_ += 4;
      section(std::nullopt);
      y_ += 4;
      newGroup();
    }
    ImGui::SetCursorScreenPos(ImVec2(x0_, top));
    ImGui::Dummy(ImVec2(w_, y_ - top));
  }

 private:
  const NotesData& d_;
  const std::optional<NoteSelection>& sel_;
  NoteListOut& out_;
  const Tokens& t_;
  ImDrawList* dl_ = nullptr;
  float x0_ = 0, y_ = 0, w_ = 0;
  bool searching_ = false;
  std::vector<const Note*> notes_;
  std::vector<const NoteFile*> files_;

  std::vector<const Note*> notesIn(const std::optional<std::string>& groupId) const {
    std::vector<const Note*> v;
    for (const Note* n : notes_)
      if (n->groupId == groupId) v.push_back(n);
    sortByOrder(v);
    return v;
  }
  std::vector<const NoteFile*> looseFilesIn(const std::optional<std::string>& groupId) const {
    std::vector<const NoteFile*> v;
    for (const NoteFile* f : files_)
      if (!f->parentNoteId && f->groupId == groupId) v.push_back(f);
    sortByOrder(v);
    return v;
  }
  std::vector<const NoteFile*> filesUnder(const std::string& noteId) const {
    std::vector<const NoteFile*> v;
    for (const NoteFile* f : files_)
      if (f->parentNoteId == noteId) v.push_back(f);
    sortByOrder(v);
    return v;
  }

  float actionAlpha(const char* key, bool rowHovered) {
    return tween(ImGui::GetID(key), rowHovered ? 1.0f : 0.0f, 120, Ease::Ease);
  }

  // ---- search box: padding 6px 8px; gap 6px; --surface-sunken; margin-bottom 4px.
  void drawSearch() {
    const float h = 12.5f * 1.5f + 12;
    const ImVec2 a(x0_, y_), b(x0_ + w_, y_ + h);
    dl_->AddRectFilled(a, b, t_.surfaceSunken, t_.radiusSm);
    drawIcon(dl_, IconId::Search, ImVec2(a.x + 8, a.y + (h - 14) * 0.5f), 14.0f, t_.textTertiary);
    const bool searching = !g_list.query.empty() && searching_;
    const float clearW = searching ? 12 + 6 : 0;
    rich::InputStyle is;
    is.fontSize = 12.5f;
    is.padding = ImVec2(0, 0);
    is.border = false;
    is.focusOutline = false;
    is.transparent = true;
    is.rounding = 0;
    is.placeholder = "Search notes\xE2\x80\xA6";
    is.width = w_ - 16 - 14 - 6 - clearW;
    ImGui::SetCursorScreenPos(ImVec2(a.x + 8 + 14 + 6, a.y + 6));
    if (rich::input("##search", &g_list.query, is).changed) requestRedraw();
    if (searching) {
      const ImVec2 p(b.x - 8 - 12, a.y + (h - 12) * 0.5f);
      ImGui::SetCursorScreenPos(p);
      if (ImGui::InvisibleButton("##clear", ImVec2(12, 12))) g_list.query.clear();
      const bool hov = ImGui::IsItemHovered();
      if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
      drawIcon(dl_, IconId::Close, p, 12.0f, hov ? t_.textPrimary : t_.textTertiary);
    }
    y_ += h + 4;  // margin-bottom
  }

  void dropLine(ImVec2 a, ImVec2 b) {
    // box-shadow: inset 0 2px 0 0 var(--accent)
    dl_->PushClipRect(a, b, true);
    dl_->AddRectFilled(a, ImVec2(b.x, a.y + 2), t_.accent, t_.radiusSm, ImDrawFlags_RoundTop);
    dl_->PopClipRect();
  }

  // ---- note rows
  void noteRow(const Note& note, float gapBefore) {
    y_ += gapBefore;
    ImGui::PushID(note.id.c_str());
    const bool active = sel_ && sel_->type == NoteSelection::Type::Note && sel_->id == note.id;
    const std::vector<const NoteFile*> children = filesUnder(note.id);
    const bool hasChildren = !children.empty();
    const bool expanded = searching_ || g_list.expandedNotes.count(note.id) > 0;
    const ImVec2 a(x0_, y_), b(x0_ + w_, y_ + kNoteRowH);
    const bool hov = hoverRect(a, b);
    const float r = t_.radiusSm;

    if (note.color) drawColorGradient(dl_, a, b, *note.color, r);
    else if (hov) dl_->AddRectFilled(a, b, t_.surfaceHover, r);
    else if (active) dl_->AddRectFilled(a, b, t_.surfaceSunken, r);
    if (active) dl_->AddRect(a, b, t_.border, r, 1.0f);

    float x = a.x + 10;
    if (hasChildren) {
      const ImVec2 p(x, a.y + (kNoteRowH - 16) * 0.5f);
      ImGui::SetCursorScreenPos(p);
      if (ImGui::InvisibleButton("##chev", ImVec2(16, 16))) {
        if (g_list.expandedNotes.count(note.id)) g_list.expandedNotes.erase(note.id);
        else g_list.expandedNotes.insert(note.id);
      }
      const bool ch = ImGui::IsItemHovered();
      if (ch) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
      tooltip(expanded ? "Hide attached files" : "Show attached files");
      const float deg = tween(ImGui::GetID("##chev-rot"), expanded ? 0.0f : -90.0f, 140, Ease::Ease);
      rich::drawChevron(dl_, ImVec2(p.x + 2, p.y + 2), 12.0f, ch ? t_.textPrimary : t_.textTertiary, deg);
    }
    x += 16 + 8;
    const float alpha = actionAlpha("##actions", hov);
    const float ax = b.x - 10 - 22 - 2 - 22;
    const float ay = a.y + (kNoteRowH - 22) * 0.5f;
    if (smallIconButton("##attach", ImVec2(ax, ay), 22, IconId::Paperclip, 13, alpha))
      beginAttach(Target{note.groupId, note.id});
    tooltip("Attach file under this note");
    if (smallIconButton("##delete", ImVec2(ax + 24, ay), 22, IconId::Trash, 13, alpha)) out_.deleteNote = note.id;

    const float textW = ax - 8 - x;
    const std::string title = note.title.empty() ? "Untitled note" : note.title;
    drawText(dl_, ImVec2(x, a.y + 9), ellipsize(title, textW, 13.0f, 600), TextStyle{13.0f, 600, t_.textPrimary, 1.5f});
    drawText(dl_, ImVec2(x, a.y + 9 + 19.5f + 2), rich::formatNumericDate(note.updatedAt),
             TextStyle{11.0f, 400, t_.textTertiary, 1.5f});

    // The row itself: click selects, drag moves, drops land here.
    ImGui::SetCursorScreenPos(a);
    if (ImGui::InvisibleButton("##row", ImVec2(w_, kNoteRowH))) out_.select = NoteSelection{NoteSelection::Type::Note, note.id};
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    if (!searching_ && ImGui::BeginDragDropSource(ImGuiDragDropFlags_None)) {
      ImGui::SetDragDropPayload(kNotePayload, note.id.data(), note.id.size());
      text(title, TextStyle{13.0f, 600});
      ImGui::EndDragDropSource();
    }
    if (!searching_ && ImGui::BeginDragDropTarget()) {
      const ImGuiDragDropFlags f = ImGuiDragDropFlags_AcceptBeforeDelivery | ImGuiDragDropFlags_AcceptNoDrawDefaultRect;
      if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload(kNotePayload, f)) {
        dropLine(a, b);
        const std::string id = payloadString(p);
        if (p->IsDelivery() && id != note.id) moveNote(id, note.groupId, note.order);
      }
      if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload(kFilePayload, f)) {
        dropLine(a, b);
        if (p->IsDelivery()) moveFile(payloadString(p), note.groupId, note.id, kEnd);
      }
      ImGui::EndDragDropTarget();
    }
    y_ = b.y;
    ImGui::PopID();
    if (expanded)
      for (const NoteFile* f : children) fileRow(*f, true, 2.0f);
  }

  // ---- file rows
  void fileRow(const NoteFile& file, bool nested, float gapBefore) {
    y_ += gapBefore;
    ImGui::PushID(file.id.c_str());
    const bool active = sel_ && sel_->type == NoteSelection::Type::File && sel_->id == file.id;
    const float indent = nested ? 18.0f : 0.0f;
    const ImVec2 a(x0_ + indent, y_), b(x0_ + w_, y_ + kFileRowH);
    const bool hov = hoverRect(a, b);
    if (hov) dl_->AddRectFilled(a, b, t_.surfaceHover, t_.radiusSm);
    else if (active) dl_->AddRectFilled(a, b, t_.surfaceSunken, t_.radiusSm);
    if (active) dl_->AddRect(a, b, t_.border, t_.radiusSm, 1.0f);
    const IconId ic = file.kind == NoteFileKind::Image   ? IconId::Image
                      : file.kind == NoteFileKind::Audio ? IconId::Music
                                                         : IconId::File;
    drawIcon(dl_, ic, ImVec2(a.x + 10, a.y + (kFileRowH - 13) * 0.5f), 13.0f, t_.textTertiary);
    // .note-list__item-delete: 20px round, always visible.
    const ImVec2 dp(b.x - 10 - 20, a.y + 6);
    if (smallIconButton("##delete", dp, 20, IconId::Trash, 13, 1.0f, 0, 0, 10.0f)) out_.deleteFile = file.id;
    const float nx = a.x + 10 + 13 + 7;
    drawText(dl_, ImVec2(nx, a.y + (kFileRowH - 18.75f) * 0.5f), ellipsize(file.name, dp.x - 7 - nx, 12.5f, 400),
             TextStyle{12.5f, 400, hov ? t_.textPrimary : t_.textSecondary, 1.5f});

    ImGui::SetCursorScreenPos(a);
    if (ImGui::InvisibleButton("##row", ImVec2(b.x - a.x, kFileRowH)))
      out_.select = NoteSelection{NoteSelection::Type::File, file.id};
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    if (!searching_ && ImGui::BeginDragDropSource(ImGuiDragDropFlags_None)) {
      ImGui::SetDragDropPayload(kFilePayload, file.id.data(), file.id.size());
      text(file.name, TextStyle{12.5f, 400});
      ImGui::EndDragDropSource();
    }
    if (!searching_ && ImGui::BeginDragDropTarget()) {
      const ImGuiDragDropFlags f = ImGuiDragDropFlags_AcceptBeforeDelivery | ImGuiDragDropFlags_AcceptNoDrawDefaultRect;
      if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload(kFilePayload, f)) {
        dropLine(a, b);
        const std::string id = payloadString(p);
        if (p->IsDelivery() && id != file.id) moveFile(id, file.groupId, file.parentNoteId, file.order);
      }
      ImGui::EndDragDropTarget();
    }
    y_ = b.y;
    ImGui::PopID();
  }

  // Drop onto a group header / the Ungrouped header: move to the end of that section.
  bool sectionDropTarget(const std::optional<std::string>& groupId) {
    bool over = false;
    if (ImGui::BeginDragDropTarget()) {
      const ImGuiDragDropFlags f = ImGuiDragDropFlags_AcceptBeforeDelivery | ImGuiDragDropFlags_AcceptNoDrawDefaultRect;
      if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload(kNotePayload, f)) {
        over = true;
        if (p->IsDelivery()) moveNote(payloadString(p), groupId, kEnd);
      }
      if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload(kFilePayload, f)) {
        over = true;
        if (p->IsDelivery()) moveFile(payloadString(p), groupId, std::nullopt, kEnd);
      }
      ImGui::EndDragDropTarget();
    }
    return over;
  }

  void section(const std::optional<std::string>& groupId) {
    // .note-list__section: column, gap 2px, min-height 4px.
    const float top = y_;
    const auto ns = notesIn(groupId);
    const auto fs = looseFilesIn(groupId);
    for (size_t i = 0; i < ns.size(); ++i) noteRow(*ns[i], i > 0 ? 2.0f : 0.0f);
    for (size_t i = 0; i < fs.size(); ++i) fileRow(*fs[i], false, (i > 0 || !ns.empty()) ? 2.0f : 0.0f);
    y_ = std::max(y_, top + 4);
  }

  void drawGroup(const NoteGroup& group) {
    ImGui::PushID(group.id.c_str());
    const bool isCollapsed = g_list.collapsed.count(group.id) > 0;
    y_ += 6;  // margin-top
    const ImVec2 a(x0_, y_), b(x0_ + w_, y_ + kHeaderH);
    const bool hov = hoverRect(a, b);
    // The drop highlight needs to know about this frame's drag: draw the header
    // into its own channel order (background first) by submitting the drop
    // target box before the contents.
    ImGui::SetCursorScreenPos(a);
    ImGui::InvisibleButton("##header", ImVec2(w_, kHeaderH), ImGuiButtonFlags_AllowOverlap);
    const bool dropOver = sectionDropTarget(group.id);
    if (dropOver) dl_->AddRectFilled(a, b, setAlpha(t_.accent, 0.18f), 6.0f);
    else if (group.color) drawColorGradient(dl_, a, b, *group.color, 6.0f);
    const ImU32 fg = dropOver ? t_.accent : t_.textTertiary;

    float x = a.x + 8;
    {
      const ImVec2 p(x, a.y + (kHeaderH - 16) * 0.5f);
      ImGui::SetCursorScreenPos(p);
      if (ImGui::InvisibleButton("##chev", ImVec2(16, 16))) {
        if (isCollapsed) g_list.collapsed.erase(group.id);
        else g_list.collapsed.insert(group.id);
      }
      if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
      const float deg = tween(ImGui::GetID("##chev-rot"), isCollapsed ? -90.0f : 0.0f, 140, Ease::Ease);
      rich::drawChevron(dl_, ImVec2(p.x + 2, p.y + 2), 12.0f, t_.textTertiary, deg);
    }
    x += 16 + 6;
    drawIcon(dl_, IconId::Folder, ImVec2(x, a.y + (kHeaderH - 13) * 0.5f), 13.0f, fg);
    x += 13 + 6;

    const float alpha = actionAlpha("##actions", hov);
    const float ax = b.x - 8 - 22 * 3 - 2 * 2;
    const float ay = a.y + (kHeaderH - 22) * 0.5f;
    const float nameW = ax - 6 - x;
    if (g_list.editingGroupId == group.id) {
      rich::InputStyle is;
      is.fontSize = 11.0f;
      is.padding = ImVec2(5, 2);
      is.rounding = 4.0f;
      is.borderColor = t_.accent;
      is.focusOutline = false;
      is.width = nameW;
      is.autoFocus = true;
      ImGui::SetCursorScreenPos(ImVec2(x, a.y + (kHeaderH - rich::inputHeight(is)) * 0.5f));
      const rich::InputResult r = rich::input("##rename", &g_list.editingGroupName, is);
      if (r.submitted || r.deactivated) {
        updateGroup(group.id, NoteGroupFormInput{g_list.editingGroupName, group.color});
        g_list.editingGroupId.clear();
      }
    } else {
      const std::string name = ellipsize(rich::upperAscii(group.name), nameW, 11.0f, 700);
      const ImVec2 np(x, a.y + (kHeaderH - 16.5f) * 0.5f);
      drawText(dl_, np, name, TextStyle{11.0f, 700, fg, 1.5f});
      ImGui::SetCursorScreenPos(np);
      ImGui::InvisibleButton("##name", ImVec2(std::max(1.0f, nameW), 16.5f));
      if (ImGui::IsItemHovered()) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_TextInput);
        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
          g_list.editingGroupId = group.id;
          g_list.editingGroupName = group.name;
        }
      }
      tooltip("Double-click to rename");
      sectionDropTarget(group.id);
    }

    // Actions: colour, attach, delete.
    const std::string popupId = "##gcolor";
    if (smallIconButton("##palette", ImVec2(ax, ay), 22, IconId::Palette, 13, alpha)) ImGui::OpenPopup(popupId.c_str());
    tooltip("Group color");
    detail::PanelStyle ps;
    ps.width = 190;
    ps.padding = ImVec2(10, 10);
    ps.rounding = 10;
    if (detail::beginPanelPopup(popupId.c_str(), ImVec2(ax + 22 - 190, ay + 22 + 4), ps)) {
      std::optional<std::string> picked;
      if (colorSwatchGrid(std::nullopt, false, 7.0f, &picked)) {
        updateGroup(group.id, NoteGroupFormInput{group.name, picked});
        ImGui::CloseCurrentPopup();
      }
      detail::endPanelPopup();
    }
    if (smallIconButton("##attach", ImVec2(ax + 24, ay), 22, IconId::Paperclip, 13, alpha))
      beginAttach(Target{group.id, std::nullopt});
    tooltip("Add file to this group");
    if (smallIconButton("##delete", ImVec2(ax + 48, ay), 22, IconId::Trash, 13, alpha)) removeGroup(group.id);
    tooltip("Delete group (contents move to Ungrouped)");

    y_ = b.y;
    if (!isCollapsed) {
      y_ += 2;  // .note-list__group gap
      section(group.id);
    }
    ImGui::PopID();
  }

  void ungroupedHeader() {
    ImGui::PushID("##ungrouped");
    y_ += 10;  // margin-top
    const ImVec2 a(x0_, y_), b(x0_ + w_, y_ + kHeaderH);
    const bool hov = hoverRect(a, b);
    ImGui::SetCursorScreenPos(a);
    ImGui::InvisibleButton("##header", ImVec2(w_, kHeaderH), ImGuiButtonFlags_AllowOverlap);
    const bool dropOver = sectionDropTarget(std::nullopt);
    if (dropOver) dl_->AddRectFilled(a, b, setAlpha(t_.accent, 0.18f), 6.0f);
    drawText(dl_, ImVec2(a.x + 8, a.y + (kHeaderH - 16.5f) * 0.5f), "UNGROUPED",
             TextStyle{11.0f, 700, dropOver ? t_.accent : t_.textTertiary, 1.5f});
    const float alpha = actionAlpha("##actions", hov);
    if (smallIconButton("##attach", ImVec2(b.x - 8 - 22, a.y + (kHeaderH - 22) * 0.5f), 22, IconId::Paperclip, 13, alpha))
      beginAttach(Target{});
    tooltip("Add file");
    y_ = b.y;
    ImGui::PopID();
  }

  void newGroup() {
    y_ += 8;  // margin-top
    if (g_list.addingGroup) {
      rich::InputStyle is;
      is.fontSize = 12.5f;
      is.padding = ImVec2(10, 7);
      is.borderColor = t_.accent;
      is.focusOutline = false;
      is.placeholder = "Group name\xE2\x80\xA6";
      is.width = w_;
      is.autoFocus = true;
      ImGui::SetCursorScreenPos(ImVec2(x0_, y_));
      const rich::InputResult r = rich::input("##new-group", &g_list.newGroupName, is);
      if (r.escaped) {
        g_list.newGroupName.clear();
        g_list.addingGroup = false;
      } else if (r.submitted || r.deactivated) {
        const std::string name = trimmed(g_list.newGroupName);
        if (!name.empty()) createGroup(NoteGroupFormInput{name, std::nullopt});
        g_list.newGroupName.clear();
        g_list.addingGroup = false;
      }
      y_ += rich::inputHeight(is);
      return;
    }
    const float h = 12 * 1.5f + 14 + 2;
    const ImVec2 a(x0_, y_), b(x0_ + w_, y_ + h);
    ImGui::SetCursorScreenPos(a);
    if (ImGui::InvisibleButton("##new-group-btn", ImVec2(w_, h))) {
      g_list.addingGroup = true;
      requestRedraw();
    }
    const bool hov = ImGui::IsItemHovered();
    if (hov) {
      ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
      dl_->AddRectFilled(a, b, t_.surfaceHover, t_.radiusSm);
    }
    detail::drawDashedRoundedRect(dl_, a, b, t_.radiusSm, t_.border, 1.0f, 4.0f, 3.0f);
    const ImU32 c = hov ? t_.textPrimary : t_.textSecondary;
    drawIcon(dl_, IconId::Plus, ImVec2(a.x + 11, a.y + (h - 13) * 0.5f), 13.0f, c);
    drawText(dl_, ImVec2(a.x + 11 + 13 + 5, a.y + 8), "New group", TextStyle{12.0f, 600, c, 1.5f});
    y_ = b.y;
  }
};

}  // namespace

NoteListOut noteList(const NotesData& data, const std::optional<NoteSelection>& selection) {
  // Auto-expand a note when it becomes the open selection.
  if (selection != g_list.lastSelection) {
    g_list.lastSelection = selection;
    if (selection && selection->type == NoteSelection::Type::Note) g_list.expandedNotes.insert(selection->id);
  }
  NoteListOut out;
  ImGui::PushID("##note-list");
  ListDrawer(data, selection, out).draw();
  ImGui::PopID();
  return out;
}

}  // namespace shiba::ui::notes
