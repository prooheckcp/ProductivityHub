// pages/Notes.tsx + Notes.css.
//
// SHIBA_DEBUG_STATE (screenshots only):
//   notes.pdf    open a note with an expanded PDF block. If no note has a PDF
//                block, a "PDF sample" note is created (also when no PDF file resolves) with a small generated
//                PDF in the identity's attachments folder (scratch data only).
//   notes.file   select the first tree file in the FileViewer
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>

#include "../../rich/files.hpp"
#include "../../rich/inputs.hpp"
#include "notes_parts.hpp"
#include "notes_util.hpp"
#include "shiba/core/ids.hpp"
#include "shiba/ui/services.hpp"

namespace shiba::ui::notes {
namespace {

struct PageState {
  std::optional<NoteSelection> selection;
  std::string deletingNoteId;
  bool deletingNote = false;
  std::string deletingFileId;
  bool deletingFile = false;
  bool listCollapsed = false;  // localStorage 'notesListCollapsed' (in memory here)
  std::string appliedOpenNoteId;
  float sidebarContentH = 0;
};
PageState g_page;

std::string debugState() {
  const char* v = std::getenv("SHIBA_DEBUG_STATE");
  return v ? std::string(v) : std::string();
}

bool debugOnce(const char* key) {
  static std::set<std::string> used;
  if (debugState() != key || used.count(key)) return false;
  used.insert(key);
  return true;
}

// A small two-page PDF (Helvetica text and a few shapes), built by hand.
std::string samplePdf() {
  std::vector<std::string> objs;
  objs.push_back("<< /Type /Catalog /Pages 2 0 R >>");
  objs.push_back("<< /Type /Pages /Kids [4 0 R 6 0 R] /Count 2 >>");
  objs.push_back("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>");
  auto page = [&](int contentObj, const std::string& stream) {
    objs.push_back("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] /Resources << /Font << /F1 3 0 R >> >> "
                   "/Contents " + std::to_string(contentObj) + " 0 R >>");
    objs.push_back("<< /Length " + std::to_string(stream.size()) + " >>\nstream\n" + stream + "\nendstream");
  };
  page(5,
       "0.36 0.42 0.95 rg 72 680 468 60 re f\n"
       "BT /F1 26 Tf 1 1 1 rg 90 702 Td (Shiba Track sample PDF) Tj ET\n"
       "BT /F1 14 Tf 0.1 0.1 0.12 rg 72 640 Td (Rendered natively with PDFium on a worker thread.) Tj ET\n"
       "BT /F1 12 Tf 0.3 0.3 0.33 rg 72 610 Td (Zoom with the toolbar or Ctrl/Cmd + wheel; only visible pages are rasterised.) Tj ET\n"
       "0.95 0.6 0.2 rg 72 420 140 140 re f 0.2 0.7 0.45 rg 236 420 140 140 re f 0.9 0.3 0.35 rg 400 420 140 140 re f\n"
       "BT /F1 11 Tf 0.45 0.45 0.5 rg 72 80 Td (Page 1 of 2) Tj ET");
  page(7,
       "BT /F1 22 Tf 0.1 0.1 0.12 rg 72 720 Td (Second page) Tj ET\n"
       "0.85 0.87 0.92 RG 2 w 72 700 m 540 700 l S\n"
       "BT /F1 12 Tf 0.3 0.3 0.33 rg 72 670 Td (Scrolling down loads this page when it comes into view.) Tj ET\n"
       "BT /F1 11 Tf 0.45 0.45 0.5 rg 72 80 Td (Page 2 of 2) Tj ET");
  std::string out = "%PDF-1.4\n";
  std::vector<size_t> offsets;
  for (size_t i = 0; i < objs.size(); ++i) {
    offsets.push_back(out.size());
    out += std::to_string(i + 1) + " 0 obj\n" + objs[i] + "\nendobj\n";
  }
  const size_t xref = out.size();
  out += "xref\n0 " + std::to_string(objs.size() + 1) + "\n0000000000 65535 f \n";
  for (size_t off : offsets) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%010zu 00000 n \n", off);
    out += buf;
  }
  out += "trailer\n<< /Size " + std::to_string(objs.size() + 1) + " /Root 1 0 R >>\nstartxref\n" +
         std::to_string(xref) + "\n%%EOF\n";
  return out;
}

void debugOpenPdfNote(const NotesData& d) {
  for (const auto& n : d.notes)
    for (const auto& b : n.blocks)
      if (b.type == NoteBlockType::Pdf && !rich::resolveStoredPath(b.path).empty()) {
        g_page.selection = NoteSelection{NoteSelection::Type::Note, n.id};
        debugExpandFirstPdf();
        return;
      }
  if (!app().stores) return;
  const std::filesystem::path dir = app().stores->attachmentsDir();
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  const std::filesystem::path file = dir / (core::newId() + ".pdf");
  {
    std::ofstream f(file, std::ios::binary);
    const std::string bytes = samplePdf();
    f.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  }
  NoteFormInput in;
  in.title = "PDF sample";
  NoteBlock md;
  md.id = core::newId();
  md.type = NoteBlockType::Markdown;
  md.text = "## Reading list\n\nA **generated** PDF attached below. Double-click this text to edit it.";
  NoteBlock pdf;
  pdf.id = core::newId();
  pdf.type = NoteBlockType::Pdf;
  pdf.name = "shiba-sample.pdf";
  pdf.path = file.string();
  NoteBlock table;
  table.id = core::newId();
  table.type = NoteBlockType::Table;
  table.rows = {{"Paper", "Status"}, {"PDFium port", "Done"}, {"md4c notes", "Reading"}};
  NoteBlock drawing;
  drawing.id = core::newId();
  drawing.type = NoteBlockType::Drawing;
  drawing.height = 120;
  drawing.strokes = {DrawingStroke{"#2f6fed", 4, {20, 80, 60, 30, 100, 70, 140, 25, 180, 75}},
                     DrawingStroke{"#e5484d", 8, {240, 60, 320, 60}}};
  in.blocks = {md, table, drawing, pdf};
  if (auto note = createNote(in)) {
    g_page.selection = NoteSelection{NoteSelection::Type::Note, note->id};
    debugExpandFirstPdf();
  }
}

void handleCreate() {
  NoteFormInput blank;
  blank.title = "Untitled note";
  if (auto note = createNote(blank)) g_page.selection = NoteSelection{NoteSelection::Type::Note, note->id};
}

// .notes-page__list-hide / __list-show
bool sidebarToggle(const char* id, ImVec2 pos, ImVec2 size, float iconSize, bool bordered, const char* title) {
  const Tokens& t = tokens();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImGui::SetCursorScreenPos(pos);
  const bool clicked = ImGui::InvisibleButton(id, size);
  const bool hov = ImGui::IsItemHovered();
  if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  tooltip(title);
  const ImVec2 b(pos.x + size.x, pos.y + size.y);
  const float hovT = tween(ImGui::GetID((std::string(id) + "-hover").c_str()), hov ? 1.0f : 0.0f, 140, Ease::Ease);
  if (bordered) {
    // On the wallpaper: a small chrome-glass chip.
    GlassStyle gs;
    gs.level = GlassLevel::Chrome;
    gs.rounding = t.radiusSm;
    glassPanel(dl, pos, b, gs);
  }
  if (hovT > 0.01f) dl->AddRectFilled(pos, b, withAlpha(t.fillHover, hovT), t.radiusSm);
  const ImU32 c = hov ? t.textPrimary : (bordered ? t.textSecondary : t.textTertiary);
  drawIcon(dl, IconId::Sidebar, ImVec2(pos.x + (size.x - iconSize) * 0.5f, pos.y + (size.y - iconSize) * 0.5f), iconSize, c);
  return clicked;
}

void drawNotes(const Route& route) {
  const NotesData& d = useNotes();
  PageState& st = g_page;

  if (debugOnce("notes.pdf")) debugOpenPdfNote(d);
  if (debugOnce("notes.file") && !d.files.empty()) st.selection = NoteSelection{NoteSelection::Type::File, d.files.front().id};
  useNotes();  // pick up anything the debug states created (the cache reloads lazily)

  // location.state.openNoteId
  if (route.state.is_object() && route.state.contains("openNoteId") && route.state["openNoteId"].is_string()) {
    const std::string id = route.state["openNoteId"].get<std::string>();
    if (id != st.appliedOpenNoteId && findNote(d, id)) {
      st.selection = NoteSelection{NoteSelection::Type::Note, id};
      st.appliedOpenNoteId = id;
    }
  }

  // Keep a valid selection: default to the most-recently-updated note.
  if (!d.loading) {
    const bool valid = st.selection && ((st.selection->type == NoteSelection::Type::Note && findNote(d, st.selection->id)) ||
                                        (st.selection->type == NoteSelection::Type::File && findFile(d, st.selection->id)));
    if (!valid) {
      st.selection.reset();
      const Note* latest = nullptr;
      for (const auto& n : d.notes)
        if (!latest || n.updatedAt > latest->updatedAt) latest = &n;
      if (latest) st.selection = NoteSelection{NoteSelection::Type::Note, latest->id};
    }
  }

  pageHeader("Notes", "Write, organize, and attach files \xE2\x80\x94 Markdown renders live.", [&] {
    if (button("New Note##notes", ButtonOptions{ButtonVariant::Primary, IconId::Plus, 15.0f})) handleCreate();
  });
  useNotes();  // a note created by the header button is listed this frame

  const bool hasContent = !d.notes.empty() || !d.files.empty() || !d.groups.empty();
  if (!d.loading && !hasContent) {
    emptyState("No notes yet", "Create a note to start writing.", [&] {
      if (button("New Note##empty", ButtonOptions{ButtonVariant::Secondary, IconId::Plus, 15.0f})) handleCreate();
    });
  }

  if (hasContent) {
    gap(20);  // .notes-page { margin-top: 20px; display: flex; gap: 20px; align-items: flex-start }
    const ImVec2 o = ImGui::GetCursorScreenPos();
    const float avail = ImGui::GetContentRegionAvail().x;
    float leftW = 0, leftH = 0;
    if (st.listCollapsed) {
      if (sidebarToggle("##list-show", o, ImVec2(26, 44), 16, true, "Show notes list")) st.listCollapsed = false;
      leftW = 26;
      leftH = 44;
    } else {
      // .notes-page__sidebar: 260px; max-height 72vh; padding 6px; border; --surface; scrolls.
      const float vh = ImGui::GetMainViewport()->Size.y;
      const float h = std::min(st.sidebarContentH + 12 + 2, std::floor(vh * 0.72f));
      glassPanel(ImGui::GetWindowDrawList(), o, ImVec2(o.x + 260, o.y + h));  // glass card
      ImGui::SetCursorScreenPos(o);
      ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(7, 7));
      ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 10.0f);
      ImGui::BeginChild("##notes-sidebar", ImVec2(260, h), ImGuiChildFlags_AlwaysUseWindowPadding,
                        ImGuiWindowFlags_NoBackground);
      ImGui::PopStyleVar(2);
      const ImVec2 c0 = ImGui::GetCursorScreenPos();
      const float cw = ImGui::GetContentRegionAvail().x;
      // .notes-page__list-header: justify-content flex-end; padding 0 2px 4px
      if (sidebarToggle("##list-hide", ImVec2(c0.x + cw - 2 - 26, c0.y), ImVec2(26, 26), 15, false, "Minimize notes list"))
        st.listCollapsed = true;
      ImGui::SetCursorScreenPos(ImVec2(c0.x, c0.y + 26 + 4));
      const NoteListOut out = noteList(d, st.selection);
      const float contentH = ImGui::GetCursorScreenPos().y - c0.y;
      if (std::fabs(contentH - st.sidebarContentH) > 0.5f) {
        st.sidebarContentH = contentH;
        requestRedraw();
      }
      ImGui::EndChild();
      if (out.select) st.selection = out.select;
      if (!out.deleteNote.empty()) {
        st.deletingNoteId = out.deleteNote;
        st.deletingNote = true;
      }
      if (!out.deleteFile.empty()) {
        st.deletingFileId = out.deleteFile;
        st.deletingFile = true;
      }
      leftW = 260;
      leftH = h;
    }

    // .notes-page__editor: flex 1
    const float ex = o.x + leftW + 20;
    const float ew = std::max(200.0f, avail - leftW - 20);
    ImGui::SetCursorScreenPos(ImVec2(ex, o.y));
    float rightH = 0;
    const Note* selectedNote =
        st.selection && st.selection->type == NoteSelection::Type::Note ? findNote(d, st.selection->id) : nullptr;
    const NoteFile* selectedFile =
        st.selection && st.selection->type == NoteSelection::Type::File ? findFile(d, st.selection->id) : nullptr;
    if (selectedNote) {
      const std::string id = selectedNote->id;
      if (noteEditor(*selectedNote, d, ew)) {
        st.deletingNoteId = id;
        st.deletingNote = true;
      }
      rightH = ImGui::GetCursorScreenPos().y - o.y;
    } else if (selectedFile) {
      const std::string id = selectedFile->id;
      if (fileViewer(*selectedFile, ew)) {
        st.deletingFileId = id;
        st.deletingFile = true;
      }
      rightH = ImGui::GetCursorScreenPos().y - o.y;
    }
    ImGui::SetCursorScreenPos(o);
    ImGui::Dummy(ImVec2(avail, std::max(leftH, rightH)));
  }

  if (rich::confirm("Delete this note?", "This also deletes any files nested under it. This can't be undone.",
                    &st.deletingNote) == rich::Confirm::Confirmed) {
    discardNoteEditor(st.deletingNoteId);
    removeNote(st.deletingNoteId);
    if (st.selection && st.selection->type == NoteSelection::Type::Note && st.selection->id == st.deletingNoteId)
      st.selection.reset();
    st.deletingNoteId.clear();
  }
  if (rich::confirm("Delete this file?", "This removes it from the note tree. This can't be undone.",
                    &st.deletingFile) == rich::Confirm::Confirmed) {
    removeFile(st.deletingFileId);
    if (st.selection && st.selection->type == NoteSelection::Type::File && st.selection->id == st.deletingFileId)
      st.selection.reset();
    st.deletingFileId.clear();
  }
}

}  // namespace

SHIBA_SCREEN("notes", drawNotes);

}  // namespace shiba::ui::notes
