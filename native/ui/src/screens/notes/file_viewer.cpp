// features/notes/FileViewer.tsx + FileViewer.css.
#include <algorithm>
#include <cmath>
#include <memory>

#include "../../rich/audio.hpp"
#include "../../rich/files.hpp"
#include "../../rich/inputs.hpp"
#include "../../rich/pdf.hpp"
#include "notes_parts.hpp"
#include "notes_util.hpp"

namespace shiba::ui::notes {
namespace {

struct ViewerState {
  std::string fileId;
  std::string name;
  int lastFrame = -10;
  std::unique_ptr<rich::PdfView> pdf;
  std::unique_ptr<rich::AudioPlayer> audio;
};
ViewerState g_fv;

std::string trimmed(const std::string& s) {
  const size_t a = s.find_first_not_of(" \t\r\n");
  if (a == std::string::npos) return {};
  return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

}  // namespace

bool fileViewer(const NoteFile& file, float width) {
  const Tokens& t = tokens();
  const int frame = ImGui::GetFrameCount();
  if (g_fv.fileId != file.id || g_fv.lastFrame < frame - 1) {
    g_fv.fileId = file.id;
    g_fv.name = file.name;
    g_fv.pdf.reset();
    g_fv.audio.reset();
  }
  g_fv.lastFrame = frame;
  bool requestDelete = false;
  ImGui::PushID("##file-viewer");
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 o = ImGui::GetCursorScreenPos();

  // ---- Header: name, Open externally, delete (gap 8px)
  const ButtonOptions openOpts{ButtonVariant::Secondary};
  const ButtonOptions delOpts{ButtonVariant::Ghost, IconId::Close, 14.0f, false, 0.0f, "Delete file"};
  const ImVec2 openSz = buttonSize("Open externally##fv", openOpts);
  const ImVec2 delSz = buttonSize("##fv-delete", delOpts);
  rich::InputStyle ns;
  ns.fontSize = 20.0f;
  ns.weight = 700;
  ns.lineHeight = 1.2f;
  ns.padding = ImVec2(2, 4);
  ns.border = false;
  ns.focusOutline = false;
  ns.transparent = true;
  ns.rounding = 0;
  ns.width = width - 8 - openSz.x - 8 - delSz.x;
  const float headerH = std::max({openSz.y, delSz.y, rich::inputHeight(ns)});
  ImGui::SetCursorScreenPos(ImVec2(o.x, o.y + (headerH - rich::inputHeight(ns)) * 0.5f));
  const rich::InputResult r = rich::input("##name", &g_fv.name, ns);
  if (r.submitted) ImGui::ClearActiveID();
  if (r.submitted || r.deactivated) {
    const std::string n = trimmed(g_fv.name);
    if (!n.empty() && g_fv.name != file.name) renameFile(file.id, n);
  }
  ImGui::SetCursorScreenPos(ImVec2(o.x + ns.width + 8, o.y + (headerH - openSz.y) * 0.5f));
  if (button("Open externally##fv", openOpts)) rich::openExternally(file.path);
  ImGui::SetCursorScreenPos(ImVec2(o.x + width - delSz.x, o.y + (headerH - delSz.y) * 0.5f));
  if (button("##fv-delete", delOpts)) requestDelete = true;

  // ---- Body: bordered surface box.
  const float y = o.y + headerH + 12;
  const float vh72 = std::floor(ImGui::GetMainViewport()->Size.y * 0.72f);
  const ImVec2 ba(o.x, y);
  const float innerW = width - 2;
  float bodyH = 0;
  // The PDF view is its own child window (drawn after this list): its glass goes down first.
  if (file.kind == NoteFileKind::Pdf) {
    GlassStyle gs;
    gs.rounding = t.radiusSm;  // the viewer's own corners
    glassPanel(dl, ba, ImVec2(o.x + width, y + vh72 + 2), gs);
  }
  // Background first; the contents are drawn over it.
  dl->ChannelsSplit(2);
  dl->ChannelsSetCurrent(1);
  switch (file.kind) {
    case NoteFileKind::Image: {
      auto tex = rich::imageTexture(file.path);
      if (tex) {
        const ImVec2 n = tex->size();
        const float s = std::min({1.0f, innerW / std::max(1.0f, n.x), vh72 / std::max(1.0f, n.y)});
        const ImVec2 sz(std::floor(n.x * s), std::floor(n.y * s));
        const ImVec2 ia(ba.x + 1 + (innerW - sz.x) * 0.5f, ba.y + 1);
        drawImage(dl, *tex, ia, ImVec2(ia.x + sz.x, ia.y + sz.y), ImageFit::Fill,
                  sz.x >= innerW - 1 ? t.radiusLg - 1 : t.radiusSm);
        bodyH = sz.y;
      } else if (rich::imageMissing(file.path)) {
        drawIcon(dl, IconId::Image, ImVec2(ba.x + width * 0.5f - 12, ba.y + 40), 24.0f, t.textTertiary);
        bodyH = 104;
      }
      break;
    }
    case NoteFileKind::Pdf: {
      if (!g_fv.pdf || g_fv.pdf->path() != file.path) g_fv.pdf = std::make_unique<rich::PdfView>(file.path);
      ImGui::SetCursorScreenPos(ImVec2(ba.x + 1, ba.y + 1));
      dl->ChannelsMerge();  // the PDF view has its own child window
      withWidth(innerW, [&] { g_fv.pdf->draw("##pdf", vh72); });
      bodyH = vh72;
      break;
    }
    case NoteFileKind::Audio: {
      if (!g_fv.audio || g_fv.audio->path() != file.path) g_fv.audio = std::make_unique<rich::AudioPlayer>(file.path);
      const float pw = std::min(420.0f, innerW - 80);
      ImGui::SetCursorScreenPos(ImVec2(ba.x + 1 + (innerW - pw) * 0.5f, ba.y + 1 + 40));
      withWidth(pw, [&] { g_fv.audio->draw("##audio"); });
      bodyH = 54 + 80;
      break;
    }
    case NoteFileKind::Other: {
      const char* msg = "Preview isn\xE2\x80\x99t available for this file type.";
      const float mw = textSize(msg, 13.0f, 400).x;
      drawText(dl, ImVec2(ba.x + 1 + (innerW - mw) * 0.5f, ba.y + 1 + 40), msg, t.type.secondary);
      const ButtonOptions po{ButtonVariant::Primary};
      const ImVec2 bs = buttonSize("Open externally##fv-other", po);
      ImGui::SetCursorScreenPos(ImVec2(ba.x + 1 + (innerW - bs.x) * 0.5f, ba.y + 1 + 40 + 19.5f + 12));
      if (button("Open externally##fv-other", po)) rich::openExternally(file.path);
      bodyH = 40 + 19.5f + 12 + bs.y + 40;
      break;
    }
  }
  const ImVec2 bb(o.x + width, y + bodyH + 2);
  if (file.kind != NoteFileKind::Pdf) {
    dl->ChannelsSetCurrent(0);
    glassPanel(dl, ba, bb);  // glass card
    dl->ChannelsMerge();
  }
  ImGui::SetCursorScreenPos(o);
  ImGui::Dummy(ImVec2(width, bb.y - o.y));
  ImGui::PopID();
  return requestDelete;
}

}  // namespace shiba::ui::notes
