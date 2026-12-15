// features/notes/NoteEditor.tsx + NoteBlockView.tsx (+ their CSS).
//
// One editor at a time, keyed by note id like the React `key={note.id}`: its
// title / colour / blocks are local and saved 600 ms after the last edit, and
// flushed when another note opens or the page is left (a floating-widget hook
// runs every frame, even on other routes).
#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>

#include "../../rich/audio.hpp"
#include "../../rich/files.hpp"
#include "../../rich/inputs.hpp"
#include "../../rich/markdown.hpp"
#include "../../rich/pdf.hpp"
#include "../../widgets/util.hpp"
#include "notes_parts.hpp"
#include "notes_util.hpp"
#include "shiba/core/ids.hpp"

namespace shiba::ui::notes {
namespace {

const char* const kDrawColors[] = {"#111827", "#e5484d", "#2f6fed", "#12a150", "#f5a524"};
const float kDrawSizes[] = {2, 4, 8};

struct BlockUi {
  bool editing = false;  // markdown: textarea shown
  std::string draft;
  bool focusNextFrame = false;  // seed: show the textarea next frame so autoFocus puts the caret at the end
  float height = 0;             // last drawn height of the .note-editor__block box
  bool pdfExpanded = false;
  std::unique_ptr<rich::PdfView> pdf;
  std::unique_ptr<rich::AudioPlayer> audio;
  int drawColor = 0;
  int drawSize = 1;
  std::optional<DrawingStroke> activeStroke;
};

struct EditorState {
  std::string noteId;
  std::optional<std::string> groupId;
  std::string title;
  std::optional<std::string> color;
  std::vector<NoteBlock> blocks;
  std::string selectedId;
  bool dirty = false;
  double dirtyAt = 0;
  int lastFrame = -10;
  float contentH = 0;
  std::string draggingId;
  std::map<std::string, BlockUi> ui;
  bool debugExpandPdf = false;
  std::string debugScrollToId;  // screenshots: scroll the blocks box to this block
};
EditorState g_ed;

double nowSec() { return ImGui::GetTime(); }

void markChanged() {
  g_ed.dirty = true;
  g_ed.dirtyAt = nowSec();
  requestRedrawIn(610);
}

void flush() {
  if (!g_ed.dirty || g_ed.noteId.empty()) return;
  g_ed.dirty = false;
  NoteFormInput in;
  in.title = g_ed.title;
  in.color = g_ed.color;
  in.groupId = g_ed.groupId;
  in.blocks = g_ed.blocks;
  updateNote(g_ed.noteId, in);
}

void registerFlushHook() {
  static bool done = false;
  if (done) return;
  done = true;
  addFloatingWidget("notes-editor-autosave", 1000, [] {
    // Debounced save, and the unmount flush when the editor stopped being drawn.
    if (g_ed.dirty && (g_ed.lastFrame < ImGui::GetFrameCount() || nowSec() - g_ed.dirtyAt >= 0.6)) flush();
    return false;
  });
}

std::string trimmed(const std::string& s) {
  const size_t a = s.find_first_not_of(" \t\r\n");
  if (a == std::string::npos) return {};
  return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

BlockUi& uiFor(const NoteBlock& b) {
  auto it = g_ed.ui.find(b.id);
  if (it != g_ed.ui.end()) return it->second;
  BlockUi& u = g_ed.ui[b.id];
  u.editing = b.type == NoteBlockType::Markdown && trimmed(b.text).empty();
  u.draft = b.text;
  return u;
}

NoteBlock markdownBlock(std::string text = {}) {
  NoteBlock b;
  b.id = core::newId();
  b.type = NoteBlockType::Markdown;
  b.text = std::move(text);
  return b;
}

NoteBlock tableBlock() {
  NoteBlock b;
  b.id = core::newId();
  b.type = NoteBlockType::Table;
  b.rows = {{"Column 1", "Column 2"}, {"", ""}};
  return b;
}

NoteBlock drawingBlock() {
  NoteBlock b;
  b.id = core::newId();
  b.type = NoteBlockType::Drawing;
  b.height = 240;
  return b;
}

// Insert blocks directly after the selected block (or at the end).
void insertAfterSelected(std::vector<NoteBlock> nb) {
  if (nb.empty()) return;
  auto& v = g_ed.blocks;
  auto it = std::find_if(v.begin(), v.end(), [](const NoteBlock& b) { return b.id == g_ed.selectedId; });
  const size_t at = (!g_ed.selectedId.empty() && it != v.end()) ? static_cast<size_t>(it - v.begin()) + 1 : v.size();
  g_ed.selectedId = nb.back().id;
  v.insert(v.begin() + static_cast<long>(at), nb.begin(), nb.end());
  markChanged();
}

// Insert blocks at an absolute gap index (positioned drops).
void insertAtIndex(int index, std::vector<NoteBlock> nb) {
  if (nb.empty()) return;
  auto& v = g_ed.blocks;
  const int at = std::clamp(index, 0, static_cast<int>(v.size()));
  g_ed.selectedId = nb.back().id;
  v.insert(v.begin() + at, nb.begin(), nb.end());
  markChanged();
}

// Move an existing block to a gap index (0..len).
void moveBlock(const std::string& id, int toGap) {
  auto& v = g_ed.blocks;
  auto it = std::find_if(v.begin(), v.end(), [&](const NoteBlock& b) { return b.id == id; });
  if (it == v.end()) return;
  const int from = static_cast<int>(it - v.begin());
  NoteBlock moved = *it;
  v.erase(it);
  int at = from < toGap ? toGap - 1 : toGap;
  at = std::clamp(at, 0, static_cast<int>(v.size()));
  v.insert(v.begin() + at, std::move(moved));
  markChanged();
}

// blockFromUpload(): a picked file saved into the identity folder.
std::optional<NoteBlock> blockFromUpload(const std::string& src) {
  NoteBlock b;
  b.id = core::newId();
  switch (rich::kindForPath(src)) {
    case rich::FileKind::Image: {
      auto p = rich::saveImageFrom(src);
      if (!p) return std::nullopt;
      b.type = NoteBlockType::Image;
      b.path = *p;
      return b;
    }
    case rich::FileKind::Audio: {
      auto p = rich::saveAttachmentFrom(src);
      if (!p) return std::nullopt;
      b.type = NoteBlockType::Audio;
      b.name = rich::fileName(src);
      b.path = *p;
      return b;
    }
    case rich::FileKind::Pdf: {
      auto p = rich::saveAttachmentFrom(src);
      if (!p) return std::nullopt;
      b.type = NoteBlockType::Pdf;
      b.name = rich::fileName(src);
      b.path = *p;
      return b;
    }
    default:
      return std::nullopt;
  }
}

// blockFromSidebarFile(): duplicated on disk so either side can be deleted.
std::optional<NoteBlock> blockFromSidebarFile(const NoteFile& f) {
  NoteBlock b;
  b.id = core::newId();
  b.name = f.name;
  std::optional<std::string> p;
  if (f.kind == NoteFileKind::Image) {
    p = rich::copyImage(f.path);
    b.type = NoteBlockType::Image;
    b.name.clear();
  } else {
    p = rich::copyAttachment(f.path);
    b.type = f.kind == NoteFileKind::Audio ? NoteBlockType::Audio : NoteBlockType::Pdf;
  }
  if (!p) return std::nullopt;
  b.path = *p;
  return b;
}

void pickInto(const std::vector<rich::FileFilter>& filters) {
  const std::string noteId = g_ed.noteId;
  rich::showOpenFileDialog(filters, true, [noteId](std::vector<std::string> picked) {
    std::vector<NoteBlock> built;
    for (const auto& p : picked)
      if (auto b = blockFromUpload(p)) built.push_back(std::move(*b));
    if (g_ed.noteId == noteId) {
      insertAfterSelected(std::move(built));
    } else {
      // The note closed while the dialog was open: don't leave orphan files.
      for (const auto& b : built) {
        if (b.type == NoteBlockType::Image) rich::deleteImageIfExists(b.path);
        else rich::deleteAttachmentIfExists(b.path);
      }
    }
  });
}

// What a block view asks of the editor.
struct BlockOp {
  bool changed = false;  // edited in place
  bool replace = false;  // replace with `next` (empty = remove)
  std::vector<NoteBlock> next;
};
BlockOp removeOp() {
  BlockOp op;
  op.replace = true;
  return op;
}

// A text-only button (font-size 11.5px; weight 600) drawn at `pos`; returns clicked.
bool textButton(const char* id, ImVec2 pos, const std::string& label, ImU32 color, ImU32 hoverColor, float* outW) {
  const float w = textSize(label, 11.5f, 600).x;
  if (outW) *outW = w;
  ImGui::SetCursorScreenPos(pos);
  const bool clicked = ImGui::InvisibleButton(id, ImVec2(std::max(1.0f, w), 17.25f));
  const bool hov = ImGui::IsItemHovered();
  if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  drawText(ImGui::GetWindowDrawList(), pos, label, TextStyle{11.5f, 600, hov ? hoverColor : color, 1.5f});
  return clicked;
}

// ---- MarkdownBlock --------------------------------------------------------------------

std::vector<std::string> splitChunks(const std::string& draft) {
  // draft.split(/\n\s*\n/).map(trim).filter(nonEmpty)
  std::vector<std::string> chunks;
  std::string cur;
  size_t i = 0;
  while (i <= draft.size()) {
    const size_t nl = draft.find('\n', i);
    const std::string line = draft.substr(i, nl == std::string::npos ? std::string::npos : nl - i);
    if (trimmed(line).empty() && !cur.empty()) {
      chunks.push_back(cur);
      cur.clear();
    } else if (!trimmed(line).empty()) {
      if (!cur.empty()) cur += '\n';
      cur += line;
    }
    if (nl == std::string::npos) break;
    i = nl + 1;
  }
  if (!cur.empty()) chunks.push_back(cur);
  std::vector<std::string> out;
  for (auto& c : chunks)
    if (!trimmed(c).empty()) out.push_back(trimmed(c));
  return out;
}

BlockOp commitMarkdown(const NoteBlock& block, BlockUi& u) {
  u.editing = false;
  const std::vector<std::string> chunks = splitChunks(u.draft);
  if (chunks.empty()) return removeOp();  // emptied: remove the block
  BlockOp op;
  op.replace = true;
  for (size_t i = 0; i < chunks.size(); ++i) {
    if (i == 0) {
      NoteBlock first = block;
      first.text = chunks[0];
      op.next.push_back(std::move(first));
    } else {
      op.next.push_back(markdownBlock(chunks[i]));
    }
  }
  return op;
}

BlockOp markdownBlockView(NoteBlock& block, BlockUi& u, float width, float* height) {
  const Tokens& t = tokens();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 o = ImGui::GetCursorScreenPos();
  BlockOp op;
  if (u.editing) {
    if (u.focusNextFrame) {
      // Seeded: skip one frame so the textarea's autoFocus places the caret at the end.
      u.focusNextFrame = false;
      requestRedraw();
      *height = 64;
      ImGui::Dummy(ImVec2(width, 64));
      return op;
    }
    rich::InputStyle is;
    is.fontSize = 13.5f;
    is.lineHeight = 1.6f;
    is.padding = ImVec2(8, 8);
    is.multiline = true;
    is.placeholder = "Write Markdown\xE2\x80\xA6 (Shift+Enter to save)";
    is.width = width;
    is.autoFocus = true;
    is.caretToEnd = true;
    // Grows with its content (the CSS textarea is resizable instead).
    const float textH = textSize(u.draft.empty() ? std::string(" ") : u.draft + " ", 13.5f, 400, width - 16 - 2 - 12).y;
    is.height = std::max(64.0f, textH + 16 + 2 + 4);
    const ImGuiID id = ImGui::GetCurrentWindow()->GetID("##md-edit");
    const bool wasActive = ImGui::GetActiveID() == id;
    const bool shiftEnter = wasActive && ImGui::GetIO().KeyShift &&
                            (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false));
    const std::string before = u.draft;
    const rich::InputResult r = rich::input("##md-edit", &u.draft, is);
    *height = is.height;
    if (shiftEnter) {
      // Shift+Enter saves and exits edit mode, same as clicking outside.
      u.draft = before;
      ImGui::ClearActiveID();
      return commitMarkdown(block, u);
    }
    if (r.deactivated) return commitMarkdown(block, u);
    return op;
  }
  // View: .note-block__markdown { padding: 6px 8px; font-size: 13.5px; min-height: 20px }
  rich::MarkdownStyle ms;
  ms.fontSize = 13.5f;
  ms.width = width - 16;
  const float mh = std::max(20.0f, rich::markdownHeight(block.text, width - 16, ms));
  const ImVec2 b(o.x + width, o.y + mh + 12);
  const bool hov = hoverRect(o, b);
  const float hovT = tween(ImGui::GetID("##md-hover"), hov ? 1.0f : 0.0f, 120, Ease::Ease);
  if (hovT > 0.01f) dl->AddRectFilled(o, b, withAlpha(t.fillHover, hovT), t.radiusSm);
  ImGui::SetCursorScreenPos(ImVec2(o.x + 8, o.y + 6));
  rich::markdown("##md-view", block.text, ms);
  if (hov) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_TextInput);
    if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
      u.draft = block.text;
      u.editing = true;
      requestRedraw();
    }
  }
  tooltip("Double-click to edit");
  *height = mh + 12;
  ImGui::SetCursorScreenPos(o);
  ImGui::Dummy(ImVec2(width, *height));
  return op;
}

// ---- TableBlock -----------------------------------------------------------------------

BlockOp tableBlockView(NoteBlock& block, float width, float* height) {
  const Tokens& t = tokens();
  BlockOp op;
  auto& rows = block.rows;
  const int colCount = rows.empty() ? 0 : static_cast<int>(rows[0].size());
  constexpr float kGutter = 20, kColW = 150, kCellH = 12.5f * 1.5f + 12;
  const float tableW = kGutter + colCount * kColW + 1;
  const float tableH = rows.size() * kCellH + 1;
  const ImVec2 o = ImGui::GetCursorScreenPos();
  // .note-block__table-wrap { overflow-x: auto }
  const bool scroll = tableW > width;
  const float scrollH = scroll ? 10.0f : 0.0f;
  if (scroll) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 8));
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 10.0f);
    ImGui::BeginChild("##table-scroll", ImVec2(width, tableH + 8 + scrollH + 8), ImGuiChildFlags_AlwaysUseWindowPadding,
                      ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_NoBackground);
  }
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 to = ImGui::GetCursorScreenPos();
  std::optional<int> removeRow, removeCol;
  for (int r = 0; r < static_cast<int>(rows.size()); ++r) {
    ImGui::PushID(r);
    const float y = to.y + r * kCellH;
    const bool rowHov = hoverRect(ImVec2(to.x, y), ImVec2(to.x + tableW, y + kCellH + 1));
    if (rows.size() > 1) {
      // Row delete in the borderless gutter, shown on row hover.
      if (smallIconButton("##rm-row", ImVec2(to.x + 2, y + (kCellH - 16) * 0.5f + 0.5f), 16, IconId::Close, 11,
                          rowHov ? 1.0f : 0.0f, 0, 0, 8.0f))
        removeRow = r;
    }
    for (int c = 0; c < colCount && c < static_cast<int>(rows[r].size()); ++c) {
      ImGui::PushID(c);
      const ImVec2 a(to.x + kGutter + c * kColW, y), b(a.x + kColW + 1, y + kCellH + 1);
      if (r == 0) dl->AddRectFilled(a, b, t.fillSubtle);
      dl->AddRect(a, b, t.border, 0.0f, 1.0f);
      if (r == 0 && colCount > 1) {
        const bool thHov = hoverRect(a, b) || hoverRect(ImVec2(b.x - 2 - 16, a.y - 8), ImVec2(b.x - 2, a.y + 8));
        if (thHov) {
          const ImVec2 cp(b.x - 1 - 2 - 16, a.y - 8);
          dl->AddCircleFilled(ImVec2(cp.x + 8, cp.y + 8), 8, t.glassTintRaised, 20);
          dl->AddCircle(ImVec2(cp.x + 8, cp.y + 8), 8, t.border, 20, 1.0f);
          if (smallIconButton("##rm-col", cp, 16, IconId::Close, 10, 1.0f, 0, 0, 8.0f)) removeCol = c;
        }
      }
      rich::InputStyle is;
      is.fontSize = 12.5f;
      is.weight = r == 0 ? 650 : 400;
      is.padding = ImVec2(8, 6);
      is.border = false;
      is.focusOutline = false;
      is.transparent = true;
      is.rounding = 0;
      is.width = kColW - 1;
      is.placeholder = r == 0 ? "Header" : nullptr;
      ImGui::SetCursorScreenPos(ImVec2(a.x + 1, a.y + 1));
      const rich::InputResult res = rich::input("##cell", &rows[r][c], is);
      if (res.changed) op.changed = true;
      if (res.active) dl->AddRect(ImVec2(a.x + 1, a.y + 1), ImVec2(b.x - 1, b.y - 1), t.accentText, 0.0f, 2.0f);
      ImGui::PopID();
    }
    ImGui::PopID();
  }
  ImGui::SetCursorScreenPos(to);
  ImGui::Dummy(ImVec2(tableW, tableH));
  if (scroll) {
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
  }
  float y = o.y + (scroll ? tableH + 16 + scrollH : tableH) + 6;
  // .note-block__table-actions
  float x = o.x;
  const float bh = 11.5f * 1.5f + 8;
  auto action = [&](const char* id, const char* label, IconId icon, float iconSize, bool danger) {
    const float w = 9 + iconSize + 3 + textSize(label, 11.5f, 600).x + 9;
    const ImVec2 a(x, y), b(x + w, y + bh);
    ImGui::SetCursorScreenPos(a);
    const bool clicked = ImGui::InvisibleButton(id, ImVec2(w, bh));
    const bool hov = ImGui::IsItemHovered();
    if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    ImDrawList* pdl = ImGui::GetWindowDrawList();
    pdl->AddRectFilled(a, b, hov ? t.fillHover : t.fillSubtle, t.radiusXs);
    const ImU32 c = danger ? t.danger : (hov ? t.textPrimary : t.textSecondary);
    drawIcon(pdl, icon, ImVec2(a.x + 9, a.y + (bh - iconSize) * 0.5f), iconSize, c);
    drawText(pdl, ImVec2(a.x + 9 + iconSize + 3, a.y + 4), label, TextStyle{11.5f, 600, c, 1.5f});
    x += w + 6;
    return clicked;
  };
  if (action("##add-row", "Row", IconId::Plus, 12, false)) {
    rows.push_back(std::vector<std::string>(static_cast<size_t>(colCount)));
    op.changed = true;
  }
  if (action("##add-col", "Column", IconId::Plus, 12, false)) {
    for (auto& row : rows) row.emplace_back();
    op.changed = true;
  }
  if (action("##delete", "Delete table", IconId::Trash, 13, true)) return removeOp();
  if (removeRow && rows.size() > 1) {
    rows.erase(rows.begin() + *removeRow);
    op.changed = true;
  }
  if (removeCol && colCount > 1) {
    for (auto& row : rows)
      if (*removeCol < static_cast<int>(row.size())) row.erase(row.begin() + *removeCol);
    op.changed = true;
  }
  *height = y + bh - o.y;
  ImGui::SetCursorScreenPos(o);
  ImGui::Dummy(ImVec2(width, *height));
  return op;
}

// ---- ImageBlock -----------------------------------------------------------------------

BlockOp imageBlockView(const NoteBlock& block, float width, float* height) {
  const Tokens& t = tokens();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 o = ImGui::GetCursorScreenPos();
  ImVec2 size(0, 0);
  auto tex = rich::imageTexture(block.path);
  if (tex) {
    const ImVec2 n = tex->size();
    const float s = std::min({1.0f, width / std::max(1.0f, n.x), 420.0f / std::max(1.0f, n.y)});
    size = ImVec2(std::floor(n.x * s), std::floor(n.y * s));
    drawImage(dl, *tex, o, ImVec2(o.x + size.x, o.y + size.y), ImageFit::Fill, t.radiusSm);
  } else if (rich::imageMissing(block.path)) {
    size = ImVec2(std::min(width, 160.0f), 100);
    dl->AddRectFilled(o, ImVec2(o.x + size.x, o.y + size.y), t.fillSubtle, t.radiusSm);
    drawIcon(dl, IconId::Image, ImVec2(o.x + size.x * 0.5f - 12, o.y + 38), 24.0f, t.textTertiary);
  }
  BlockOp op;
  if (size.x > 0) {
    // .note-block__image-remove: 24px circle, top/right 6px.
    const ImVec2 p(o.x + size.x - 6 - 24, o.y + 6);
    ImGui::SetCursorScreenPos(p);
    if (ImGui::InvisibleButton("##remove-image", ImVec2(24, 24))) op = removeOp();
    const bool hov = ImGui::IsItemHovered();
    if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    dl->AddCircleFilled(ImVec2(p.x + 12, p.y + 12), 12, rgba(0, 0, 0, hov ? 0.75f : 0.55f), 24);
    drawIcon(dl, IconId::Trash, ImVec2(p.x + 5, p.y + 5), 14.0f, IM_COL32_WHITE);
  }
  *height = size.y;
  ImGui::SetCursorScreenPos(o);
  ImGui::Dummy(ImVec2(width, std::max(0.0f, size.y)));
  return op;
}

// ---- DrawingBlock ---------------------------------------------------------------------

void drawStroke(ImDrawList* dl, ImVec2 origin, const DrawingStroke& s) {
  if (s.points.size() < 4) return;
  const ImU32 col = hex(s.color);
  const float w = static_cast<float>(s.size);
  for (size_t i = 0; i + 1 < s.points.size(); i += 2)
    dl->PathLineTo(ImVec2(origin.x + static_cast<float>(s.points[i]), origin.y + static_cast<float>(s.points[i + 1])));
  dl->PathStroke(col, w, ImDrawFlags_None);
  // lineCap / lineJoin 'round'
  if (w >= 3)
    for (size_t i = 0; i + 1 < s.points.size(); i += 2)
      dl->AddCircleFilled(ImVec2(origin.x + static_cast<float>(s.points[i]), origin.y + static_cast<float>(s.points[i + 1])),
                          w * 0.5f, col, 12);
}

BlockOp drawingBlockView(NoteBlock& block, BlockUi& u, float width, float* height) {
  const Tokens& t = tokens();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 o = ImGui::GetCursorScreenPos();
  BlockOp op;
  const float canvasH = static_cast<float>(block.height > 0 ? block.height : 240);
  const float barH = 23.25f + 12;
  const ImVec2 end(o.x + width, o.y + 1 + barH + 1 + canvasH + 1);
  // toolbar background + border-bottom
  dl->AddRectFilled(o, ImVec2(end.x, o.y + 1 + barH), t.fillSubtle, t.radiusSm, ImDrawFlags_RoundTop);
  dl->AddLine(ImVec2(o.x, o.y + 1 + barH), ImVec2(end.x, o.y + 1 + barH), t.hairline, 1.0f);
  float x = o.x + 1 + 8;
  const float cy = o.y + 1 + barH * 0.5f;
  for (int i = 0; i < 5; ++i) {
    ImGui::PushID(i);
    const ImVec2 p(x, cy - 9);
    ImGui::SetCursorScreenPos(p);
    if (ImGui::InvisibleButton("##swatch", ImVec2(18, 18))) u.drawColor = i;
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    const ImVec2 c(p.x + 9, p.y + 9);
    if (u.drawColor == i) dl->AddCircle(c, 12.0f, t.accentText, 28, 2.0f);
    dl->AddCircleFilled(c, 9, hex(kDrawColors[i]), 28);  // pen colours are data
    dl->AddCircle(c, 9.0f, t.border, 28, 1.0f);
    ImGui::PopID();
    x += 18 + 6;
  }
  auto divider = [&] {
    dl->AddLine(ImVec2(x + 2 + 0.5f, cy - 9), ImVec2(x + 2 + 0.5f, cy + 9), t.hairline, 1.0f);
    x += 2 + 1 + 2 + 6;
  };
  divider();
  for (int i = 0; i < 3; ++i) {
    ImGui::PushID(10 + i);
    const ImVec2 p(x, cy - 11);
    ImGui::SetCursorScreenPos(p);
    if (ImGui::InvisibleButton("##size", ImVec2(22, 22))) u.drawSize = i;
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    if (u.drawSize == i) dl->AddRectFilled(p, ImVec2(p.x + 22, p.y + 22), t.accentSoft, t.radiusXs);
    else if (ImGui::IsItemHovered()) dl->AddRectFilled(p, ImVec2(p.x + 22, p.y + 22), t.fillHover, t.radiusXs);
    dl->AddCircleFilled(ImVec2(p.x + 11, p.y + 11), (kDrawSizes[i] + 2) * 0.5f,
                        u.drawSize == i ? t.accentText : t.textSecondary, 16);
    ImGui::PopID();
    x += 22 + 6;
  }
  divider();
  auto barButton = [&](const char* id, const char* label, bool disabled, bool danger) {
    const float w = label ? textSize(label, 11.5f, 600).x + 12 : 13 + 12;
    const ImVec2 a(x, cy - 23.25f * 0.5f), b(x + w, cy + 23.25f * 0.5f);
    ImGui::SetCursorScreenPos(a);
    if (disabled) ImGui::BeginDisabled();
    const bool clicked = ImGui::InvisibleButton(id, ImVec2(w, 23.25f));
    if (disabled) ImGui::EndDisabled();
    const bool hov = !disabled && ImGui::IsItemHovered();
    if (hov) {
      ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
      dl->AddRectFilled(a, b, danger ? t.dangerSoft : t.fillHover, t.radiusXs);
    }
    const float alpha = disabled ? 0.4f : 1.0f;
    const ImU32 c = danger ? t.danger : (hov ? t.textPrimary : t.textSecondary);
    if (label) drawText(dl, ImVec2(a.x + 6, a.y + 3), label, TextStyle{11.5f, 600, withAlpha(c, alpha), 1.5f});
    else drawIcon(dl, IconId::Trash, ImVec2(a.x + 6, cy - 6.5f), 13.0f, withAlpha(c, alpha));
    x += w + 6;
    return clicked && !disabled;
  };
  if (barButton("##undo", "Undo", block.strokes.empty(), false)) {
    block.strokes.pop_back();
    op.changed = true;
  }
  if (barButton("##clear", "Clear", block.strokes.empty(), false)) {
    block.strokes.clear();
    op.changed = true;
  }
  if (barButton("##delete", nullptr, false, true)) return removeOp();

  // Canvas: white, crosshair; strokes are in canvas CSS pixels.
  const ImVec2 ca(o.x + 1, o.y + 1 + barH + 1), cb(end.x - 1, end.y - 1);
  dl->AddRectFilled(ca, cb, IM_COL32_WHITE, t.radiusSm, ImDrawFlags_RoundBottom);  // the canvas is paper
  ImGui::SetCursorScreenPos(ca);
  ImGui::InvisibleButton("##canvas", ImVec2(std::max(1.0f, cb.x - ca.x), canvasH));
  if (ImGui::IsItemHovered() || ImGui::IsItemActive()) ImGui::SetMouseCursor(ImGuiMouseCursor_Arrow);
  const ImVec2 m = ImGui::GetIO().MousePos;
  const double lx = m.x - ca.x, ly = m.y - ca.y;
  if (ImGui::IsItemActivated()) {
    DrawingStroke s;
    s.color = kDrawColors[u.drawColor];
    s.size = kDrawSizes[u.drawSize];
    s.points = {lx, ly};
    u.activeStroke = s;
  } else if (ImGui::IsItemActive() && u.activeStroke) {
    auto& pts = u.activeStroke->points;
    if (pts.size() < 2 || pts[pts.size() - 2] != lx || pts.back() != ly) {
      pts.push_back(lx);
      pts.push_back(ly);
      requestRedraw();
    }
  }
  if (ImGui::IsItemDeactivated() && u.activeStroke) {
    block.strokes.push_back(std::move(*u.activeStroke));
    u.activeStroke.reset();
    op.changed = true;
  }
  dl->PushClipRect(ca, cb, true);
  for (const auto& s : block.strokes) drawStroke(dl, ca, s);
  if (u.activeStroke) drawStroke(dl, ca, *u.activeStroke);
  dl->PopClipRect();
  dl->AddRect(o, end, t.border, t.radiusSm, 1.0f);
  *height = end.y - o.y;
  ImGui::SetCursorScreenPos(o);
  ImGui::Dummy(ImVec2(width, *height));
  return op;
}

// ---- PdfBlock / AudioBlock ------------------------------------------------------------

// .note-block__pdf-bar / __audio-bar: padding 6px 10px; gap 8px; sunken; border-bottom.
constexpr float kBarH = 20 + 12;

BlockOp pdfBlockView(const NoteBlock& block, BlockUi& u, float width, float* height) {
  const Tokens& t = tokens();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 o = ImGui::GetCursorScreenPos();
  BlockOp op;
  const ImVec2 barB(o.x + width, o.y + 1 + kBarH);
  dl->AddRectFilled(o, barB, t.fillSubtle, t.radiusSm, u.pdfExpanded ? ImDrawFlags_RoundTop : ImDrawFlags_RoundAll);
  float x = o.x + 1 + 10;
  const float cy = o.y + 1 + kBarH * 0.5f;
  {
    const ImVec2 p(x, cy - 10);
    ImGui::SetCursorScreenPos(p);
    if (ImGui::InvisibleButton("##toggle", ImVec2(20, 20))) u.pdfExpanded = !u.pdfExpanded;
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    const float deg = tween(ImGui::GetID("##toggle-rot"), u.pdfExpanded ? 0.0f : -90.0f, 140, Ease::Ease);
    rich::drawChevron(dl, ImVec2(p.x + 3.5f, p.y + 3.5f), 13.0f, t.textTertiary, deg);
    x += 20 + 8;
  }
  const float openW = textSize("Open externally", 11.5f, 600).x;
  const float delX = barB.x - 1 - 10 - 13;
  const float openX = delX - 8 - openW;
  {
    const float nameW = std::max(1.0f, openX - 8 - x);
    const ImVec2 p(x, cy - 18.75f * 0.5f);
    ImGui::SetCursorScreenPos(p);
    if (ImGui::InvisibleButton("##name", ImVec2(nameW, 18.75f))) u.pdfExpanded = !u.pdfExpanded;
    const bool hov = ImGui::IsItemHovered();
    if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    tooltip("Click to preview");
    drawText(dl, p, ellipsize(block.name, nameW, 12.5f, 600), TextStyle{12.5f, 600, hov ? t.accentText : t.textPrimary, 1.5f});
  }
  if (textButton("##open", ImVec2(openX, cy - 17.25f * 0.5f), "Open externally", t.textSecondary, t.textPrimary, nullptr))
    rich::openExternally(block.path);
  if (smallIconButton("##delete", ImVec2(delX, cy - 8.625f), 13, IconId::Trash, 13, 1.0f, t.danger, t.danger, 0.0f, 0x01000000))
    return removeOp();
  dl->AddLine(ImVec2(o.x, barB.y), ImVec2(barB.x, barB.y), t.hairline, 1.0f);
  float y = barB.y + 1;
  if (u.pdfExpanded) {
    if (!u.pdf || u.pdf->path() != block.path) u.pdf = std::make_unique<rich::PdfView>(block.path);
    ImGui::SetCursorScreenPos(ImVec2(o.x + 1, y));
    withWidth(width - 2, [&] { u.pdf->draw("##pdf", 460.0f, false); });
    y += 460;
  } else {
    u.pdf.reset();  // the iframe is only mounted while expanded
  }
  const ImVec2 end(o.x + width, y + 1);
  dl->AddRect(o, end, t.border, t.radiusSm, 1.0f);
  *height = end.y - o.y;
  ImGui::SetCursorScreenPos(o);
  ImGui::Dummy(ImVec2(width, *height));
  return op;
}

BlockOp audioBlockView(const NoteBlock& block, BlockUi& u, float width, float* height) {
  const Tokens& t = tokens();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 o = ImGui::GetCursorScreenPos();
  BlockOp op;
  const ImVec2 barB(o.x + width, o.y + 1 + kBarH);
  dl->AddRectFilled(o, barB, t.fillSubtle, t.radiusSm, ImDrawFlags_RoundTop);
  const float cy = o.y + 1 + kBarH * 0.5f;
  const float delX = barB.x - 1 - 10 - 13;
  const float nx = o.x + 1 + 10;
  drawText(dl, ImVec2(nx, cy - 18.75f * 0.5f), ellipsize(block.name, delX - 8 - nx, 12.5f, 600),
           TextStyle{12.5f, 600, t.textPrimary, 1.5f});
  if (smallIconButton("##delete", ImVec2(delX, cy - 8.625f), 13, IconId::Trash, 13, 1.0f, t.danger, t.danger, 0.0f, 0x01000000)) {
    if (u.audio) u.audio->stop();
    return removeOp();
  }
  dl->AddLine(ImVec2(o.x, barB.y), ImVec2(barB.x, barB.y), t.hairline, 1.0f);
  if (!u.audio || u.audio->path() != block.path) u.audio = std::make_unique<rich::AudioPlayer>(block.path);
  const float py = barB.y + 1 + 8;
  ImGui::SetCursorScreenPos(ImVec2(o.x + 1 + 10, py));
  withWidth(width - 2 - 20, [&] { u.audio->draw("##audio"); });
  const ImVec2 end(o.x + width, py + 54 + 8 + 1);
  dl->AddRect(o, end, t.border, t.radiusSm, 1.0f);
  *height = end.y - o.y;
  ImGui::SetCursorScreenPos(o);
  ImGui::Dummy(ImVec2(width, *height));
  return op;
}

BlockOp blockView(NoteBlock& block, float width, float* height) {
  BlockUi& u = uiFor(block);
  switch (block.type) {
    case NoteBlockType::Markdown: return markdownBlockView(block, u, width, height);
    case NoteBlockType::Table: return tableBlockView(block, width, height);
    case NoteBlockType::Image: return imageBlockView(block, width, height);
    case NoteBlockType::Drawing: return drawingBlockView(block, u, width, height);
    case NoteBlockType::Audio: return audioBlockView(block, u, width, height);
    case NoteBlockType::Pdf: break;
  }
  return pdfBlockView(block, u, width, height);
}

void resetFor(const Note& note) {
  g_ed.ui.clear();  // drops PDF views and stops audio
  g_ed.noteId = note.id;
  g_ed.groupId = note.groupId;
  g_ed.title = note.title;
  g_ed.color = note.color;
  g_ed.blocks = note.blocks;
  g_ed.selectedId.clear();
  g_ed.dirty = false;
  g_ed.contentH = 0;
  g_ed.draggingId.clear();
}

// Start typing with no text box focused: focus the last markdown block (or
// create one) and feed it the typed characters.
void typeToFocus() {
  ImGuiIO& io = ImGui::GetIO();
  if (io.InputQueueCharacters.empty() || io.KeyCtrl || io.KeySuper || io.KeyAlt) return;
  if (ImGui::GetActiveID() != 0 || io.WantTextInput) return;
  if (ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) return;
  std::string typed;
  for (ImWchar c : io.InputQueueCharacters) {
    if (c < 32 || c == 127) continue;
    char buf[5] = {};
    ImTextCharToUtf8(buf, c);
    typed += buf;
  }
  if (typed.empty()) return;
  io.InputQueueCharacters.resize(0);
  NoteBlock* target = nullptr;
  for (auto it = g_ed.blocks.rbegin(); it != g_ed.blocks.rend(); ++it)
    if (it->type == NoteBlockType::Markdown) {
      target = &*it;
      break;
    }
  if (!target) {
    g_ed.blocks.push_back(markdownBlock());
    target = &g_ed.blocks.back();
    markChanged();
  }
  BlockUi& u = uiFor(*target);
  if (!u.editing) u.draft = target->text;
  u.editing = true;
  u.draft += typed;
  u.focusNextFrame = true;
  g_ed.selectedId = target->id;
  requestRedraw();
}

// The toolbar buttons: padding 6px 11px; radius 7px; 12px/600; icon 14 + gap 5.
bool toolbarButton(const char* label, IconId icon, ImVec2 pos, float* outW) {
  const Tokens& t = tokens();
  const float w = 11 + 14 + 5 + textSize(label, 12.0f, 600).x + 11 + 2;
  const float h = 18 + 12 + 2;
  *outW = w;
  ImGui::SetCursorScreenPos(pos);
  const bool clicked = ImGui::InvisibleButton(label, ImVec2(w, h));
  const bool hov = ImGui::IsItemHovered();
  if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 b(pos.x + w, pos.y + h);
  // Secondary-button look: control glass, inner highlight, input border; eased hover/press.
  const detail::Interaction ia = detail::interaction(ImGui::GetItemID(), hov, ImGui::IsItemActive());
  dl->AddRectFilled(pos, b, detail::lerpColor(t.controlBg, t.controlBgHover, ia.hover), t.radiusMd);
  if (ia.press > 0.01f) dl->AddRectFilled(pos, b, withAlpha(t.fillPressed, ia.press), t.radiusMd);
  drawInnerHighlight(dl, pos, b, t.radiusMd, t.glassHighlight);
  dl->AddRect(pos, b, t.inputBorder, t.radiusMd, 1.0f);
  const ImU32 c = hov ? t.textPrimary : t.textSecondary;
  drawIcon(dl, icon, ImVec2(pos.x + 12, pos.y + (h - 14) * 0.5f), 14.0f, c);
  drawText(dl, ImVec2(pos.x + 12 + 14 + 5, pos.y + 7), label, TextStyle{12.0f, 600, c, 1.5f});
  return clicked;
}

}  // namespace

void flushNoteEditor() { flush(); }

void debugExpandFirstPdf() { g_ed.debugExpandPdf = true; }

void discardNoteEditor(const std::string& noteId) {
  if (g_ed.noteId == noteId) {
    g_ed.dirty = false;
    g_ed.ui.clear();
    g_ed.noteId.clear();
  }
}

bool noteEditor(const Note& note, const NotesData& data, float width) {
  registerFlushHook();
  const int frame = ImGui::GetFrameCount();
  if (g_ed.noteId != note.id || g_ed.lastFrame < frame - 1) {
    if (g_ed.noteId != note.id) flush();
    resetFor(note);
  }
  g_ed.lastFrame = frame;
  g_ed.groupId = note.groupId;
  if (g_ed.debugExpandPdf) {
    for (const auto& b : g_ed.blocks)
      if (b.type == NoteBlockType::Pdf && !rich::resolveStoredPath(b.path).empty()) {
        uiFor(b).pdfExpanded = true;
        g_ed.debugScrollToId = b.id;
        break;
      }
    g_ed.debugExpandPdf = false;
  }
  typeToFocus();

  const Tokens& t = tokens();
  bool requestDelete = false;
  ImGui::PushID("##note-editor");
  ImDrawList* pdl = ImGui::GetWindowDrawList();
  const ImVec2 o = ImGui::GetCursorScreenPos();

  // ---- Header: title, colour picker, delete
  const float btnH = 15 + 14 + 2;
  rich::InputStyle ts;
  ts.fontSize = 22.0f;
  ts.weight = 700;
  ts.lineHeight = 1.2f;  // inputs keep line-height: normal
  ts.padding = ImVec2(2, 4);
  ts.border = false;
  ts.focusOutline = false;
  ts.transparent = true;
  ts.rounding = 0;
  ts.placeholder = "Untitled note";
  const float colorW = 9 + 15 + 6 + 14 + 9 + 2, delW = 9 + 15 + 9 + 2;
  ts.width = width - 8 - colorW - 8 - delW;
  const float headerH = std::max(btnH, rich::inputHeight(ts));
  ImGui::SetCursorScreenPos(ImVec2(o.x, o.y + (headerH - rich::inputHeight(ts)) * 0.5f));
  if (rich::input("##title", &g_ed.title, ts).changed) markChanged();
  {
    const ImVec2 a(o.x + ts.width + 8, o.y + (headerH - btnH) * 0.5f), b(a.x + colorW, a.y + btnH);
    ImGui::SetCursorScreenPos(a);
    if (ImGui::InvisibleButton("##color-btn", ImVec2(colorW, btnH))) ImGui::OpenPopup("##color-pop");
    const bool hov = ImGui::IsItemHovered();
    if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    tooltip("Note color");
    const detail::Interaction ia = detail::interaction(ImGui::GetID("##color-btn"), hov, ImGui::GetActiveID() == ImGui::GetID("##color-btn"));
    pdl->AddRectFilled(a, b, detail::lerpColor(t.controlBg, t.controlBgHover, ia.hover), t.radiusMd);
    if (ia.press > 0.01f) pdl->AddRectFilled(a, b, withAlpha(t.fillPressed, ia.press), t.radiusMd);
    drawInnerHighlight(pdl, a, b, t.radiusMd, t.glassHighlight);
    pdl->AddRect(a, b, ImGui::IsPopupOpen("##color-pop") ? t.accentText : t.inputBorder, t.radiusMd, 1.0f);
    drawIcon(pdl, IconId::Palette, ImVec2(a.x + 10, a.y + 8), 15.0f, hov ? t.textPrimary : t.textSecondary);
    const ImVec2 dc(a.x + 10 + 15 + 6 + 7, a.y + btnH * 0.5f);
    pdl->AddCircleFilled(dc, 7, g_ed.color ? hex(*g_ed.color) : t.inputBg, 24);
    pdl->AddCircle(dc, 7.0f, t.inputBorderHover, 24, 1.0f);
    detail::PanelStyle ps;
    ps.width = 200;
    ps.padding = ImVec2(11, 11);
    ps.rounding = 8;
    if (detail::beginPanelPopup("##color-pop", ImVec2(b.x - 200, b.y + 6), ps)) {
      std::optional<std::string> picked;
      if (colorSwatchGrid(g_ed.color, true, 8.0f, &picked)) {
        g_ed.color = picked;
        markChanged();
        ImGui::CloseCurrentPopup();
      }
      detail::endPanelPopup();
    }
    const ImVec2 da(b.x + 8, a.y), db(da.x + delW, a.y + btnH);
    ImGui::SetCursorScreenPos(da);
    if (ImGui::InvisibleButton("##delete-note", ImVec2(delW, btnH))) requestDelete = true;
    const bool dh = ImGui::IsItemHovered();
    if (dh) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    tooltip("Delete note");
    const detail::Interaction di = detail::interaction(ImGui::GetID("##delete-note"), dh, ImGui::GetActiveID() == ImGui::GetID("##delete-note"));
    pdl->AddRectFilled(da, db, t.controlBg, t.radiusMd);
    if (di.hover > 0.01f) pdl->AddRectFilled(da, db, withAlpha(t.dangerSoft, di.hover), t.radiusMd);
    if (di.press > 0.01f) pdl->AddRectFilled(da, db, withAlpha(t.dangerSoft, di.press), t.radiusMd);
    drawInnerHighlight(pdl, da, db, t.radiusMd, t.glassHighlight);
    pdl->AddRect(da, db, detail::lerpColor(t.inputBorder, setAlpha(t.danger, 0.45f), di.hover), t.radiusMd, 1.0f);
    drawIcon(pdl, IconId::Trash, ImVec2(da.x + 10, da.y + 8), 15.0f, dh ? t.danger : t.textSecondary);
  }
  float y = o.y + headerH + 12;

  // ---- Toolbar (flex-wrap; gap 6px)
  {
    struct Tool {
      const char* label;
      IconId icon;
    };
    const Tool tools[] = {{"Text", IconId::Note},   {"Table", IconId::Table}, {"Draw", IconId::Draw},
                          {"Image", IconId::Image}, {"PDF", IconId::File},    {"Audio", IconId::Music}};
    float x = o.x;
    const float h = 32;
    for (int i = 0; i < 6; ++i) {
      const float w = 11 + 14 + 5 + textSize(tools[i].label, 12.0f, 600).x + 11 + 2;
      if (x > o.x && x + w > o.x + width) {
        x = o.x;
        y += h + 6;
      }
      float bw = 0;
      if (toolbarButton(tools[i].label, tools[i].icon, ImVec2(x, y), &bw)) {
        switch (i) {
          case 0: insertAfterSelected({markdownBlock()}); break;
          case 1: insertAfterSelected({tableBlock()}); break;
          case 2: insertAfterSelected({drawingBlock()}); break;
          case 3: pickInto(rich::imageFilters()); break;
          case 4: pickInto(rich::pdfFilters()); break;
          default: pickInto(rich::audioFilters()); break;
        }
      }
      x += bw + 6;
    }
    y += h + 12;
  }

  // ---- Blocks: padding 14px; gap 10px; min-height 320px; max-height 66vh; scrolls
  const float vh = ImGui::GetMainViewport()->Size.y;
  const float boxH = std::clamp(g_ed.contentH + 28 + 2, 320.0f, std::max(320.0f, std::floor(vh * 0.66f)));
  const ImVec2 ba(o.x, y), bb(o.x + width, y + boxH);
  // The page: a glass card; a note colour (user data) washes over it, lighter
  // on the dark interface so the light text stays readable.
  glassPanel(pdl, ba, bb);
  if (g_ed.color) {
    pdl->AddRectFilled(ba, bb, setAlpha(hex(*g_ed.color), t.dark ? 0.22f : 0.34f), t.radiusLg);
    pdl->AddRect(ba, bb, t.glassBorder, t.radiusLg, 1.0f);
  }
  ImGui::SetCursorScreenPos(ba);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(15, 15));
  ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 10.0f);
  ImGui::BeginChild("##blocks", ImVec2(width, boxH), ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoBackground);
  ImGui::PopStyleVar(2);
  // ImGui clips a child flush with its top and bottom edges, so blocks scrolled
  // past the card would show over its rounded rim; keep them a few pixels inside.
  ImGui::PushClipRect(ImVec2(ba.x, ba.y + 4.0f), ImVec2(bb.x, bb.y - 4.0f), true);

  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 co = ImGui::GetCursorScreenPos();
  const float W = ImGui::GetContentRegionAvail().x;
  float cy = co.y;
  bool anyDropOver = false;
  std::optional<int> dropGap;
  struct PendingDrop {
    int gap = 0;
    std::string blockId;
    std::string fileId;
  };
  std::optional<PendingDrop> pendingDrop;
  std::optional<std::pair<std::string, BlockOp>> pendingOp;
  std::vector<std::pair<ImVec2, ImVec2>> rects;

  if (!ImGui::GetDragDropPayload()) g_ed.draggingId.clear();

  auto acceptDrops = [&](int gapIndex) {
    const ImGuiDragDropFlags f = ImGuiDragDropFlags_AcceptBeforeDelivery | ImGuiDragDropFlags_AcceptNoDrawDefaultRect;
    if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload(kBlockPayload, f)) {
      anyDropOver = true;
      dropGap = gapIndex;
      if (p->IsDelivery()) pendingDrop = PendingDrop{gapIndex, payloadString(p), {}};
    }
    if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload(kFilePayload, f)) {
      anyDropOver = true;
      dropGap = gapIndex;
      if (p->IsDelivery()) pendingDrop = PendingDrop{gapIndex, {}, payloadString(p)};
    }
  };

  if (g_ed.blocks.empty()) {
    TextStyle es = t.type.secondary;
    es.wrap = true;
    text("This note is empty. Add a block above, or drag an image or PDF here.", es);
    cy = ImGui::GetCursorScreenPos().y;
  }
  for (size_t i = 0; i < g_ed.blocks.size(); ++i) {
    NoteBlock& block = g_ed.blocks[i];
    ImGui::PushID(block.id.c_str());
    BlockUi& u = uiFor(block);
    const float prevH = u.height > 0 ? u.height : 40;
    const ImVec2 a(co.x, cy), b(co.x + W, cy + prevH);
    const bool hov = hoverRect(a, b);
    const bool dragging = g_ed.draggingId == block.id;
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && pointerIn(a, b)) g_ed.selectedId = block.id;
    const int vtx0 = dl->VtxBuffer.Size;

    // Grip: drag to reorder.
    const ImVec2 gp(a.x + 3, a.y + 3);
    const float gh = std::max(1.0f, prevH - 6);
    ImGui::SetCursorScreenPos(gp);
    ImGui::InvisibleButton("##grip", ImVec2(20, gh));
    const bool gripHov = ImGui::IsItemHovered();
    if (gripHov) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
    tooltip("Drag to reorder");
    if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_None)) {
      ImGui::SetDragDropPayload(kBlockPayload, block.id.data(), block.id.size());
      g_ed.draggingId = block.id;
      text(block.type == NoteBlockType::Markdown ? ellipsize(block.text, 240, 12.5f, 400) : std::string("Block"),
           TextStyle{12.5f, 400});
      ImGui::EndDragDropSource();
    }
    const float gripAlpha = tween(ImGui::GetID("##grip-alpha"), hov ? 1.0f : 0.0f, 120, Ease::Ease);
    if (gripAlpha > 0.01f) {
      if (gripHov) dl->AddRectFilled(gp, ImVec2(gp.x + 20, gp.y + gh), withAlpha(t.fillHover, gripAlpha), t.radiusXs);
      drawIcon(dl, IconId::Grip, ImVec2(gp.x + 3, gp.y + gh * 0.5f - 7), 14.0f,
               withAlpha(gripHov ? t.textPrimary : t.textTertiary, gripAlpha));
    }

    // Content
    const float cw = W - 6 - 20 - 6;
    ImGui::SetCursorScreenPos(ImVec2(a.x + 3 + 20 + 6, a.y + 3));
    float contentH = 0;
    BlockOp op;
    withWidth(cw, [&] { op = blockView(block, cw, &contentH); });
    const float h = contentH + 6;
    if (block.id == g_ed.debugScrollToId) ImGui::SetScrollY(std::max(0.0f, a.y - co.y - 4));
    if (std::fabs(h - u.height) > 0.5f) {
      u.height = h;
      requestRedraw();
    }
    if (op.changed) markChanged();
    if (op.replace && !pendingOp) pendingOp = std::make_pair(block.id, std::move(op));
    if (dragging)
      for (int v = vtx0; v < dl->VtxBuffer.Size; ++v) {
        ImU32& c = dl->VtxBuffer[v].col;
        c = withAlpha(c, 0.4f);
      }

    const ImVec2 bEnd(a.x + W, a.y + h);
    rects.emplace_back(a, bEnd);
    if (ImGui::BeginDragDropTargetCustom(ImRect(a, bEnd), ImGui::GetID("##drop"))) {
      const int gapIndex = static_cast<int>(i) + (ImGui::GetIO().MousePos.y - a.y > h * 0.5f ? 1 : 0);
      acceptDrops(gapIndex);
      ImGui::EndDragDropTarget();
    }
    ImGui::PopID();
    cy = a.y + h + 10;
  }
  if (!g_ed.blocks.empty()) cy -= 10;
  const float newContentH = cy - co.y;
  if (std::fabs(newContentH - g_ed.contentH) > 0.5f) {
    g_ed.contentH = newContentH;
    requestRedraw();
  }
  ImGui::SetCursorScreenPos(co);
  ImGui::Dummy(ImVec2(W, std::max(1.0f, newContentH)));

  // Click empty space to deselect (the next added block goes to the end).
  if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && ImGui::IsWindowHovered() && !ImGui::IsAnyItemHovered()) {
    bool onBlock = false;
    for (const auto& r : rects)
      if (ImGui::IsMouseHoveringRect(r.first, r.second, false)) onBlock = true;
    if (!onBlock) g_ed.selectedId.clear();
  }

  // Selection ring + drop markers, over the blocks.
  for (size_t i = 0; i < rects.size(); ++i) {
    const auto& [a, b] = rects[i];
    if (g_ed.blocks[i].id == g_ed.selectedId)
      dl->AddRect(a, b, setAlpha(t.accentText, 0.5f), t.radiusSm, 2.0f, ImDrawFlags_StrokeOutside);
    if (dropGap && *dropGap == static_cast<int>(i)) {
      dl->PushClipRect(a, b, true);
      dl->AddRectFilled(a, ImVec2(b.x, a.y + 3), t.accent, t.radiusSm, ImDrawFlags_RoundTop);
      dl->PopClipRect();
    }
    if (dropGap && *dropGap == static_cast<int>(i) + 1) {
      dl->PushClipRect(a, b, true);
      dl->AddRectFilled(ImVec2(a.x, b.y - 3), b, t.accent, t.radiusSm, ImDrawFlags_RoundBottom);
      dl->PopClipRect();
    }
  }
  ImGui::PopClipRect();
  ImGui::EndChild();

  // The whole editor is a drop zone too (falls back to the end).
  const ImVec2 editorMin = o, editorMax(o.x + width, bb.y);
  if (ImGui::BeginDragDropTargetCustom(ImRect(editorMin, editorMax), ImGui::GetID("##editor-drop"))) {
    acceptDrops(static_cast<int>(g_ed.blocks.size()));
    ImGui::EndDragDropTarget();
  }
  if (anyDropOver) {
    // .note-editor--drag-over: outline 2px dashed accent, offset 6px.
    detail::drawDashedRoundedRect(pdl, ImVec2(editorMin.x - 7, editorMin.y - 7), ImVec2(editorMax.x + 7, editorMax.y + 7),
                                  t.radiusLg + 6, t.accentText, 2.0f, 6.0f, 4.0f);
    if (g_ed.blocks.empty()) {
      pdl->AddRectFilled(editorMin, editorMax, t.accentSoft, t.radiusLg);
      const char* msg = "Drop to add to this note";
      const ImVec2 ts2 = textSize(msg, 14.0f, 700);
      drawText(pdl, ImVec2((editorMin.x + editorMax.x - ts2.x) * 0.5f, (editorMin.y + editorMax.y - 21) * 0.5f), msg,
               TextStyle{14.0f, 700, t.accentText, 1.5f});
    }
  }

  // Apply deferred edits.
  if (pendingOp) {
    auto& v = g_ed.blocks;
    auto it = std::find_if(v.begin(), v.end(), [&](const NoteBlock& b) { return b.id == pendingOp->first; });
    if (it != v.end()) {
      const size_t at = static_cast<size_t>(it - v.begin());
      v.erase(it);
      v.insert(v.begin() + static_cast<long>(at), pendingOp->second.next.begin(), pendingOp->second.next.end());
      bool kept = false;
      for (const auto& nb : pendingOp->second.next)
        if (nb.id == pendingOp->first) kept = true;
      if (!kept) g_ed.ui.erase(pendingOp->first);
      markChanged();
    }
  }
  if (pendingDrop) {
    if (!pendingDrop->blockId.empty()) {
      moveBlock(pendingDrop->blockId, pendingDrop->gap);
    } else if (const NoteFile* f = findFile(data, pendingDrop->fileId)) {
      if (auto nb = blockFromSidebarFile(*f)) insertAtIndex(pendingDrop->gap, {std::move(*nb)});
    }
    g_ed.draggingId.clear();
  }

  ImGui::SetCursorScreenPos(o);
  ImGui::Dummy(ImVec2(width, bb.y - o.y));
  ImGui::PopID();
  return requestDelete;
}

}  // namespace shiba::ui::notes
