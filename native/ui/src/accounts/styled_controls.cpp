#include "styled_controls.hpp"

#include <imgui_internal.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <cmath>

#include "../widgets/util.hpp"
#include "shiba/ui/flags.hpp"
#include "shiba/ui/anim.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/fonts.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/text.hpp"
#include "shiba/ui/theme.hpp"

namespace shiba::ui::accounts {

size_t utf8Length(const std::string& s) {
  size_t n = 0;
  for (unsigned char c : s)
    if ((c & 0xC0) != 0x80) ++n;
  return n;
}

void utf8Truncate(std::string* s, size_t n) {
  size_t count = 0;
  for (size_t i = 0; i < s->size(); ++i) {
    if ((static_cast<unsigned char>((*s)[i]) & 0xC0) != 0x80) {
      if (count == n) {
        s->resize(i);
        return;
      }
      ++count;
    }
  }
}

std::string trim(const std::string& s) {
  const auto b = s.find_first_not_of(" \t\r\n");
  if (b == std::string::npos) return {};
  const auto e = s.find_last_not_of(" \t\r\n");
  return s.substr(b, e - b + 1);
}

float styledInputHeight(const InputStyle& st) { return st.fontSize * st.lineHeight + 2 * st.padding.y + 2.0f; }

bool styledInput(const char* idStr, std::string* value, const InputStyle& st, bool* submitted) {
  const Tokens& t = tokens();
  const ImGuiID id = ImGui::GetID(idStr);
  const bool focused = ImGui::GetActiveID() == id;
  const bool hoveredBefore = GImGui->HoveredIdPreviousFrame == id;
  pushFont(st.fontSize, st.fontWeight);
  // CSS box: border 1 + padding + a line box; ImGui centres the glyph box in the frame.
  const float glyph = glyphBoxHeight(st.fontSize, st.fontWeight);
  const float height = styledInputHeight(st);
  // Whole-pixel padding keeps the glyphs on the pixel grid (crisp text).
  const float padY = std::floor((height - glyph) * 0.5f);
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(st.padding.x + 1.0f, padY));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, st.radius);
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
  // Sunken glass (DESIGN.md "Controls"): inputBg, inputBorder, hover border, accent
  // border + 3px focus ring while focused.
  const float hoverT = tween(detail::subId(id, "hover"), hoveredBefore || focused ? 1.0f : 0.0f, 140, Ease::Ease);
  const ImU32 border = st.border ? st.border : detail::lerpColor(t.inputBorder, t.inputBorderHover, hoverT);
  const ImU32 focusBorder = st.focusBorder ? st.focusBorder : setAlpha(t.accentText, 0.7f);
  ImGui::PushStyleColor(ImGuiCol_Border, focused ? focusBorder : border);
  const ImU32 bg = st.background ? st.background : t.inputBg;
  ImGui::PushStyleColor(ImGuiCol_FrameBg, bg);
  ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, bg);
  ImGui::PushStyleColor(ImGuiCol_FrameBgActive, bg);
  ImGui::PushStyleColor(ImGuiCol_Text, st.textColor ? st.textColor : t.textPrimary);
  ImGui::PushStyleColor(ImGuiCol_TextDisabled, st.placeholderColor ? st.placeholderColor : t.textTertiary);  // ::placeholder
  const float w = st.width > 0 ? st.width : ImGui::GetContentRegionAvail().x;
  ImGuiInputTextFlags flags = st.password ? ImGuiInputTextFlags_Password : 0;
  if (st.autoFocus && !ImGui::IsAnyItemActive() && ImGui::GetFrameCount() > 1) {
    static ImGuiID focusedOnce = 0;
    if (focusedOnce != id) {
      ImGui::SetKeyboardFocusHere();
      focusedOnce = id;
    }
  }
  ImGui::SetNextItemWidth(w);
  // Right padding for an overlaid button: shrink the text area via a clip.
  bool changed = st.placeholder ? ImGui::InputTextWithHint(idStr, st.placeholder, value, flags)
                                : ImGui::InputText(idStr, value, flags);
  const bool active = ImGui::IsItemActive();
  if (submitted) *submitted = (active || ImGui::IsItemDeactivated()) && ImGui::IsKeyPressed(ImGuiKey_Enter, false);
  ImGui::PopStyleColor(6);
  ImGui::PopStyleVar(3);
  popFont();
  if (changed && st.maxLength > 0 && utf8Length(*value) > static_cast<size_t>(st.maxLength))
    utf8Truncate(value, static_cast<size_t>(st.maxLength));
  if (active != focused || ImGui::IsItemHovered() != hoveredBefore) requestRedraw();
  // Focus ring: 3px outside the border, eased in (st.focusRing overrides the colour).
  const float ringT = tween(detail::subId(id, "ring"), active ? 1.0f : 0.0f, 140, Ease::Ease);
  if (ringT > 0) {
    const ImVec2 min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
    const ImU32 ring = st.focusRing ? st.focusRing : t.focusRing;
    ImGui::GetWindowDrawList()->AddRect(ImVec2(min.x - 1.5f, min.y - 1.5f), ImVec2(max.x + 1.5f, max.y + 1.5f),
                                        withAlpha(ring, ringT), st.radius + 1.5f, 3.0f);
  }
  if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_TextInput);
  return changed;
}

BoxState boxButton(const char* idStr, ImVec2 size, bool disabled) {
  BoxState s;
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return s;
  const ImGuiID id = window->GetID(idStr);
  const ImRect bb(window->DC.CursorPos, ImVec2(window->DC.CursorPos.x + size.x, window->DC.CursorPos.y + size.y));
  ImGui::ItemSize(bb);
  if (!ImGui::ItemAdd(bb, id)) return s;
  if (disabled) {
    ImGui::BeginDisabled();
    ImGui::ButtonBehavior(bb, id, &s.hovered, &s.held);
    ImGui::EndDisabled();
    s.hovered = s.held = false;
    return s;
  }
  s.clicked = ImGui::ButtonBehavior(bb, id, &s.hovered, &s.held);
  if (s.hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  return s;
}

bool nativeSelect(const char* idStr, std::string* value, const std::vector<SelectOption>& options, const SelectStyle& st) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return false;
  const Tokens& t = tokens();
  const ImGuiID id = window->GetID(idStr);
  const float lineH = st.fontSize * 1.2f;
  const float w = st.width > 0 ? std::min(st.width, std::max(40.0f, ImGui::GetContentRegionAvail().x))
                               : std::max(40.0f, ImGui::GetContentRegionAvail().x);
  const float h = lineH + 2 * st.padding.y + 2;
  const ImRect bb(window->DC.CursorPos, ImVec2(window->DC.CursorPos.x + w, window->DC.CursorPos.y + h));
  ImGui::ItemSize(bb);
  if (!ImGui::ItemAdd(bb, id)) return false;
  bool hovered = false, held = false;
  const bool pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held);
  if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  const std::string popupId = std::string("##native-select") + idStr;
  if (pressed) ImGui::OpenPopup(popupId.c_str());
  const bool open = ImGui::IsPopupOpen(popupId.c_str());
  ImDrawList* dl = window->DrawList;
  // Sunken glass trigger (DESIGN.md "select"): inputBg, inputBorder, hover border,
  // accent border + focus ring while the menu is open.
  const ImU32 bg = st.background ? st.background : t.inputBg;
  const float radius = st.radius > 0 ? st.radius : t.radiusMd;
  const float hoverT = tween(id, hovered ? 1.0f : 0.0f, 150, Ease::Ease);
  const float openT = tween(detail::subId(id, "open"), open ? 1.0f : 0.0f, 140, Ease::Ease);
  dl->AddRectFilled(bb.Min, bb.Max, st.hoverBackground ? detail::lerpColor(bg, st.hoverBackground, hoverT) : bg, radius);
  const ImU32 idleBorder = st.border ? st.border : detail::lerpColor(t.inputBorder, t.inputBorderHover, hoverT);
  dl->AddRect(bb.Min, bb.Max, detail::lerpColor(idleBorder, setAlpha(t.accentText, 0.7f), openT), radius, 1.0f);
  if (openT > 0)
    dl->AddRect(ImVec2(bb.Min.x - 1.5f, bb.Min.y - 1.5f), ImVec2(bb.Max.x + 1.5f, bb.Max.y + 1.5f), withAlpha(t.focusRing, openT),
                radius + 1.5f, 3.0f);
  const SelectOption* selected = nullptr;
  for (const auto& o : options)
    if (o.value == *value) selected = &o;
  const float x = bb.Min.x + 1 + st.padding.x;
  const float y = std::round(bb.Min.y + (h - lineH) * 0.5f);
  const float chevronX = bb.Max.x - 1 - 8.0f - 12.0f;
  TextStyle vs = t.type.body;
  vs.size = st.fontSize;
  vs.lineHeight = 1.2f;
  const float labelX = selected != nullptr && drawFlag(dl, selected->flag, ImVec2(x, bb.Min.y + (h - kFlagH) * 0.5f))
                           ? x + kFlagW + 8.0f
                           : x;
  drawText(dl, ImVec2(labelX, y), ellipsize(selected ? selected->label : "", chevronX - 6 - labelX, vs), vs);
  drawIcon(dl, IconId::ChevronDown, ImVec2(chevronX, y + (lineH - 12.0f) * 0.5f), 12.0f,
           detail::lerpColor(t.textTertiary, t.textSecondary, hoverT));

  bool changed = false;
  detail::PanelStyle ps;
  ps.width = std::max(w, 200.0f);
  ps.padding = ImVec2(4, 4);
  ps.rounding = 8.0f;
  if (detail::beginPanelPopup(popupId.c_str(), ImVec2(bb.Min.x, bb.Max.y + 4), ps)) {
    // Menu rows (DESIGN.md "Popover / menu"): 30px-ish, radius 8, hover fillHover,
    // selected accentSoft + a check in accentText.
    const float itemH = std::round(st.fontSize * 1.5f + 10.0f);
    const float innerW = ps.width - 2 - 8;
    ImGui::SetNextWindowSizeConstraints(ImVec2(innerW, 0), ImVec2(innerW, 320.0f));
    ImGui::BeginChild("##opts", ImVec2(innerW, 0), ImGuiChildFlags_AutoResizeY);
    ImDrawList* mdl = ImGui::GetWindowDrawList();
    for (size_t i = 0; i < options.size(); ++i) {
      const SelectOption& o = options[i];
      ImGui::PushID(static_cast<int>(i));
      const ImVec2 p = ImGui::GetCursorScreenPos();
      if (ImGui::InvisibleButton("##o", ImVec2(innerW, itemH))) {
        if (*value != o.value) changed = true;
        *value = o.value;
        ImGui::CloseCurrentPopup();
      }
      const bool hov = ImGui::IsItemHovered();
      const bool sel = o.value == *value;
      if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
      const ImVec2 rmax(p.x + innerW, p.y + itemH);
      if (sel) mdl->AddRectFilled(p, rmax, detail::styleAlpha(hov ? t.accentSoftHover : t.accentSoft), t.radiusSm);
      else if (hov) mdl->AddRectFilled(p, rmax, detail::styleAlpha(t.fillHover), t.radiusSm);
      TextStyle rs = t.type.body;
      rs.size = st.fontSize;
      rs.weight = sel ? 600 : 400;
      rs.color = sel ? t.accentText : t.textPrimary;
      const float checkW = sel ? 14.0f + 8.0f : 0.0f;
      const float indent = ImGui::IsItemVisible() && drawFlag(mdl, o.flag, ImVec2(p.x + 10, p.y + (itemH - kFlagH) * 0.5f),
                                                              ImGui::GetStyle().Alpha)
                               ? kFlagW + 8.0f
                               : 0.0f;
      drawText(mdl, ImVec2(p.x + 10 + indent, std::round(p.y + (itemH - lineBox(rs)) * 0.5f)),
               ellipsize(o.label, innerW - 20 - checkW - indent, rs), rs);
      if (sel) drawIcon(mdl, IconId::Check, ImVec2(rmax.x - 10 - 14.0f, p.y + (itemH - 14.0f) * 0.5f), 14.0f, t.accentText);
      if (sel && ImGui::IsWindowAppearing()) ImGui::SetScrollHereY(0.5f);
      ImGui::PopID();
    }
    ImGui::EndChild();
    detail::endPanelPopup();
  }
  if (changed) requestRedraw();
  return changed;
}

void fillGradient(ImDrawList* dl, ImVec2 min, ImVec2 max, float rounding, float angleDeg, ImU32 from, ImU32 to) {
  const int v0 = dl->VtxBuffer.Size;
  dl->AddRectFilled(min, max, IM_COL32_WHITE, rounding);
  // CSS gradient line: through the centre at angleDeg (0 = to top, clockwise),
  // long enough that the corners land on 0% and 100%.
  const float a = angleDeg * 3.14159265f / 180.0f;
  const ImVec2 dir(std::sin(a), -std::cos(a));
  const float w = max.x - min.x, h = max.y - min.y;
  const float len = std::fabs(w * dir.x) + std::fabs(h * dir.y);
  const ImVec2 c((min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f);
  auto ch = [](ImU32 col, int shift) { return static_cast<float>((col >> shift) & 0xFF); };
  for (int i = v0; i < dl->VtxBuffer.Size; ++i) {
    ImDrawVert& v = dl->VtxBuffer[i];
    float t = len > 0 ? ((v.pos.x - c.x) * dir.x + (v.pos.y - c.y) * dir.y) / len + 0.5f : 0.0f;
    t = std::clamp(t, 0.0f, 1.0f);
    const float shapeA = ch(v.col, IM_COL32_A_SHIFT) / 255.0f;  // 0 on the anti-aliased fringe
    auto lerp = [&](int shift) { return ch(from, shift) + (ch(to, shift) - ch(from, shift)) * t; };
    v.col = IM_COL32(static_cast<int>(lerp(IM_COL32_R_SHIFT) + 0.5f), static_cast<int>(lerp(IM_COL32_G_SHIFT) + 0.5f),
                     static_cast<int>(lerp(IM_COL32_B_SHIFT) + 0.5f),
                     static_cast<int>(lerp(IM_COL32_A_SHIFT) * shapeA + 0.5f));
  }
}

// ---- Rounded clip ----------------------------------------------------------------------

namespace {

struct ClipVert {
  ImVec2 pos, uv;
  ImVec4 col;
};

ClipVert lerpVert(const ClipVert& a, const ClipVert& b, float k) {
  ClipVert v;
  v.pos = ImVec2(a.pos.x + (b.pos.x - a.pos.x) * k, a.pos.y + (b.pos.y - a.pos.y) * k);
  v.uv = ImVec2(a.uv.x + (b.uv.x - a.uv.x) * k, a.uv.y + (b.uv.y - a.uv.y) * k);
  v.col = ImVec4(a.col.x + (b.col.x - a.col.x) * k, a.col.y + (b.col.y - a.col.y) * k, a.col.z + (b.col.z - a.col.z) * k,
                 a.col.w + (b.col.w - a.col.w) * k);
  return v;
}

}  // namespace

ClipMark clipMark(ImDrawList* dl) {
  ClipMark m;
  m.cmd = dl->CmdBuffer.Size - 1;
  m.elemCount = dl->CmdBuffer.Size > 0 ? dl->CmdBuffer.back().ElemCount : 0;
  m.vtx = dl->VtxBuffer.Size;
  m.idx = dl->IdxBuffer.Size;
  m.vtxCurrentIdx = dl->_VtxCurrentIdx;
  m.header = dl->_CmdHeader;
  return m;
}

void clipToRoundedRect(ImDrawList* dl, const ClipMark& m, ImVec2 min, ImVec2 max, float r) {
  if (dl->IdxBuffer.Size <= m.idx || m.cmd < 0) return;
  r = std::clamp(r, 0.0f, std::min(max.x - min.x, max.y - min.y) * 0.5f);
  // The clip polygon: the rounded rectangle, corners as 8-segment arcs (convex).
  std::vector<ImVec2> poly;
  const ImVec2 centres[4] = {ImVec2(max.x - r, max.y - r), ImVec2(min.x + r, max.y - r), ImVec2(min.x + r, min.y + r),
                             ImVec2(max.x - r, min.y + r)};
  constexpr int kSeg = 8;
  for (int c = 0; c < 4; ++c)
    for (int i = 0; i <= kSeg; ++i) {
      const float a = (static_cast<float>(c) + static_cast<float>(i) / kSeg) * 1.5707963f;
      poly.push_back(ImVec2(centres[c].x + std::cos(a) * r, centres[c].y + std::sin(a) * r));
    }
  // Snapshot every triangle drawn since the mark, with the command state it used.
  struct Batch {
    ImVec4 clip;
    ImTextureRef tex;
    std::vector<ClipVert> tris;
  };
  std::vector<Batch> batches;
  for (int ci = m.cmd; ci < dl->CmdBuffer.Size; ++ci) {
    const ImDrawCmd& cmd = dl->CmdBuffer[ci];
    if (cmd.UserCallback) return;  // not safe to rewrite
    unsigned first = cmd.IdxOffset, end = cmd.IdxOffset + cmd.ElemCount;
    if (ci == m.cmd) first = std::max<unsigned>(first, static_cast<unsigned>(m.idx));
    if (end <= first) continue;
    Batch b{cmd.ClipRect, cmd.TexRef, {}};
    for (unsigned k = first; k + 2 < end; k += 3) {
      for (int j = 0; j < 3; ++j) {
        const ImDrawVert& v = dl->VtxBuffer[static_cast<int>(cmd.VtxOffset + dl->IdxBuffer[static_cast<int>(k) + j])];
        b.tris.push_back({v.pos, v.uv, ImGui::ColorConvertU32ToFloat4(v.col)});
      }
    }
    batches.push_back(std::move(b));
  }
  // Roll the list back to the mark.
  dl->CmdBuffer.resize(m.cmd + 1);
  dl->CmdBuffer[m.cmd].ElemCount = m.elemCount;
  dl->VtxBuffer.resize(m.vtx);
  dl->IdxBuffer.resize(m.idx);
  dl->_VtxCurrentIdx = m.vtxCurrentIdx;
  dl->_VtxWritePtr = dl->VtxBuffer.Data + dl->VtxBuffer.Size;
  dl->_IdxWritePtr = dl->IdxBuffer.Data + dl->IdxBuffer.Size;
  dl->_CmdHeader = m.header;
  // Re-emit each triangle clipped to the polygon (Sutherland-Hodgman), as fans.
  std::vector<ClipVert> in, out;
  for (const Batch& b : batches) {
    dl->PushClipRect(ImVec2(b.clip.x, b.clip.y), ImVec2(b.clip.z, b.clip.w), false);
    dl->PushTexture(b.tex);
    for (size_t k = 0; k + 2 < b.tris.size(); k += 3) {
      in.assign(b.tris.begin() + static_cast<long>(k), b.tris.begin() + static_cast<long>(k) + 3);
      for (size_t e = 0; e < poly.size() && !in.empty(); ++e) {
        const ImVec2 a = poly[e], c = poly[(e + 1) % poly.size()];
        // Inside = left of a->c for this winding (y down, clockwise on screen).
        auto side = [&](const ImVec2& p) { return (c.x - a.x) * (p.y - a.y) - (c.y - a.y) * (p.x - a.x); };
        out.clear();
        for (size_t i = 0; i < in.size(); ++i) {
          const ClipVert& p0 = in[i];
          const ClipVert& p1 = in[(i + 1) % in.size()];
          const float s0 = side(p0.pos), s1 = side(p1.pos);
          if (s0 >= 0) out.push_back(p0);
          if ((s0 >= 0) != (s1 >= 0)) out.push_back(lerpVert(p0, p1, s0 / (s0 - s1)));
        }
        in.swap(out);
      }
      if (in.size() < 3) continue;
      const int n = static_cast<int>(in.size());
      dl->PrimReserve((n - 2) * 3, n);
      const ImDrawIdx base = static_cast<ImDrawIdx>(dl->_VtxCurrentIdx);
      for (const ClipVert& v : in) dl->PrimWriteVtx(v.pos, v.uv, ImGui::ColorConvertFloat4ToU32(v.col));
      for (int i = 1; i + 1 < n; ++i) {
        dl->PrimWriteIdx(base);
        dl->PrimWriteIdx(static_cast<ImDrawIdx>(base + i));
        dl->PrimWriteIdx(static_cast<ImDrawIdx>(base + i + 1));
      }
    }
    dl->PopTexture();
    dl->PopClipRect();
  }
}

}  // namespace shiba::ui::accounts
