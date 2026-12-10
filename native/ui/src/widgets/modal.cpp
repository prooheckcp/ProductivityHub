#include "shiba/ui/widgets/modal.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include "shiba/ui/anim.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/fonts.hpp"
#include "shiba/ui/glass.hpp"
#include "shiba/ui/icons.hpp"
#include "shiba/ui/i18n.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/text.hpp"
#include "shiba/ui/theme.hpp"
#include "shiba/ui/widgets/button.hpp"
#include "util.hpp"

namespace shiba::ui {
namespace {

// Flat modal (DESIGN.md "Modal"): raised surface, hairline, radius 12.
constexpr float kRadius = 12.0f;
constexpr float kHeaderPadX = 18.0f, kHeaderPadY = 12.0f, kClose = 26.0f;
constexpr float kBodyPad = 18.0f;
constexpr float kFooterPadX = 18.0f, kFooterPadY = 12.0f;
constexpr float kOverlayPad = 24.0f;
constexpr float kHeaderH = kHeaderPadY * 2 + kClose + 1;  // + border-bottom

struct ModalFrame {
  ImGuiID id;
  bool* open;
  ImRect panel;
  bool inFooter = false;
  float footerStartY = 0;
  float footerLeft = 0;
  bool requestClose = false;
};
std::vector<ModalFrame> g_frames;

struct Stored {
  float bodyH = 0, footerH = 0, footerW = 0;
  double openedAt = 0;
  int lastFrame = -1;  // ImGui frame count of the last beginModal call
};
std::vector<std::pair<ImGuiID, Stored>> g_stored;

Stored& stored(ImGuiID id) {
  for (auto& [k, v] : g_stored)
    if (k == id) return v;
  g_stored.emplace_back(id, Stored{});
  return g_stored.back().second;
}

}  // namespace

bool beginModal(const std::string& title, bool* open, const ModalOptions& o) {
  const std::string popupName = std::string("##modal_") + (o.id ? o.id : title.c_str());
  const ImGuiID id = ImGui::GetID(popupName.c_str());
  const bool isOpen = ImGui::IsPopupOpen(popupName.c_str());
  if (!*open) {
    // The caller flipped the flag: close the popup if it is still open.
    if (isOpen && ImGui::BeginPopupModal(popupName.c_str(), nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground)) {
      ImGui::CloseCurrentPopup();
      ImGui::EndPopup();
      requestRedraw();
    }
    return false;
  }
  Stored& st = stored(id);
  st.lastFrame = ImGui::GetFrameCount();
  if (!isOpen) {
    ImGui::OpenPopup(popupName.c_str());
    st.openedAt = ImGui::GetTime();
  }
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(vp->Pos);
  ImGui::SetNextWindowSize(vp->Size);
  // Entrance: scrim and panel fade in over 180ms while the panel rises 8px.
  const float p = std::clamp(static_cast<float>((ImGui::GetTime() - st.openedAt) * 1000.0 / 180.0), 0.0f, 1.0f);
  if (p < 1.0f) requestRedraw();
  const float e = ease(Ease::Spring, p);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_Alpha, e);
  const bool began = ImGui::BeginPopupModal(popupName.c_str(), nullptr,
                                            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                                ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar);
  ImGui::PopStyleVar(2);
  if (!began) {
    ImGui::PopStyleVar();
    return false;
  }

  const Tokens& t = tokens();
  // max-width 92vw, max-height 85vh, centred in the 24px-padded overlay.
  const float width = std::min(o.width, std::min(vp->Size.x * 0.92f, vp->Size.x - 2 * kOverlayPad));
  const float maxH = std::min(vp->Size.y * 0.85f, vp->Size.y - 2 * kOverlayPad);
  const float maxBody = std::max(40.0f, maxH - kHeaderH - st.footerH);
  const float bodyH = std::min(st.bodyH, maxBody);
  const float height = kHeaderH + bodyH + st.footerH;
  const float rise = (1.0f - e) * 8.0f;
  const ImVec2 min(std::round(vp->Pos.x + (vp->Size.x - width) * 0.5f), std::round(vp->Pos.y + (vp->Size.y - height) * 0.5f + rise));
  const ImRect panel(min, ImVec2(min.x + width, min.y + height));
  ImDrawList* dl = ImGui::GetWindowDrawList();
  Shadow sh = t.shadowLg;
  sh.color = withAlpha(sh.color, e);
  drawShadow(dl, panel.Min, panel.Max, kRadius, sh);
  GlassStyle gs;
  gs.level = GlassLevel::Raised;
  gs.rounding = kRadius;
  gs.border = false;  // drawn in endModal, over the content
  gs.shadow = false;  // the larger modal shadow is drawn above
  glassPanel(dl, panel.Min, panel.Max, gs);

  // Header: title (15px / 650) + round close button, border-bottom.
  {
    TextStyle ts = t.type.heading;
    ts.color = detail::styleAlpha(t.textPrimary);
    drawText(dl, ImVec2(panel.Min.x + kHeaderPadX, panel.Min.y + kHeaderPadY + (kClose - lineBox(ts)) * 0.5f),
             ellipsize(title, width - 2 * kHeaderPadX - kClose - 8, ts), ts);
    const ImRect close(ImVec2(panel.Max.x - kHeaderPadX - kClose, panel.Min.y + kHeaderPadY),
                       ImVec2(panel.Max.x - kHeaderPadX, panel.Min.y + kHeaderPadY + kClose));
    ImGui::SetCursorScreenPos(close.Min);
    bool hovered = false, held = false;
    ImGui::ItemSize(close);
    const ImGuiID closeId = ImGui::GetID("##close");
    ImGui::ItemAdd(close, closeId);
    const bool pressed = ImGui::ButtonBehavior(close, closeId, &hovered, &held);
    const detail::Interaction in = detail::interaction(closeId, hovered, held);
    if (in.hover > 0) dl->AddRectFilled(close.Min, close.Max, detail::styleAlpha(withAlpha(t.fillHover, in.hover * 1.4f)), t.radiusSm);
    if (in.press > 0) dl->AddRectFilled(close.Min, close.Max, detail::styleAlpha(withAlpha(t.fillPressed, in.press)), t.radiusSm);
    if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    const ImU32 xc = detail::styleAlpha(detail::lerpColor(t.textTertiary, t.textPrimary, in.hover));
    drawIcon(dl, IconId::Close, ImVec2(close.GetCenter().x - 8.0f, close.GetCenter().y - 8.0f), 16.0f, xc);
    dl->AddLine(ImVec2(panel.Min.x + 1, panel.Min.y + kHeaderH - 0.5f), ImVec2(panel.Max.x - 1, panel.Min.y + kHeaderH - 0.5f),
                detail::styleAlpha(t.hairline));
    ModalFrame f{id, open, panel};
    f.requestClose = pressed;
    g_frames.push_back(f);
  }

  // Body: scrolls past the height cap.
  ImGui::SetCursorScreenPos(ImVec2(panel.Min.x, panel.Min.y + kHeaderH));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(kBodyPad, kBodyPad));
  ImGui::SetNextWindowSizeConstraints(ImVec2(width, 0), ImVec2(width, maxBody));
  ImGui::BeginChild("##body", ImVec2(width, 0), ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding);
  ImGui::PopStyleVar();
  return true;
}

bool modalFooter() {
  ModalFrame& f = g_frames.back();
  ImGuiWindow* body = ImGui::GetCurrentWindow();
  const float contentH = body->DC.CursorMaxPos.y - body->DC.CursorStartPos.y + 2 * kBodyPad;
  ImGui::EndChild();
  if (std::fabs(contentH - stored(f.id).bodyH) > 0.5f) requestRedraw();
  stored(f.id).bodyH = contentH;
  const float y = ImGui::GetItemRectMax().y;
  ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->AddLine(ImVec2(f.panel.Min.x + 1, y + 0.5f), ImVec2(f.panel.Max.x - 1, y + 0.5f), detail::styleAlpha(tokens().hairline));
  const float w = stored(f.id).footerW;
  ImGui::SetCursorScreenPos(ImVec2(f.panel.Max.x - kFooterPadX - w, y + 1 + kFooterPadY));
  f.inFooter = true;
  f.footerStartY = y;
  ImGui::BeginGroup();
  return true;
}

void endModal() {
  ModalFrame f = g_frames.back();
  g_frames.pop_back();
  Stored& st = stored(f.id);
  if (f.inFooter) {
    ImGui::EndGroup();
    const ImVec2 sz = ImGui::GetItemRectSize();
    if (std::fabs(sz.x - st.footerW) > 0.5f) requestRedraw();
    st.footerW = sz.x;
    st.footerH = sz.y + 2 * kFooterPadY + 1;
  } else {
    ImGuiWindow* body = ImGui::GetCurrentWindow();
    const float contentH = body->DC.CursorMaxPos.y - body->DC.CursorStartPos.y + 2 * kBodyPad;
    ImGui::EndChild();
    if (std::fabs(contentH - st.bodyH) > 0.5f) requestRedraw();
    st.bodyH = contentH;
    st.footerH = 0;
  }
  ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->AddRect(f.panel.Min, f.panel.Max, detail::styleAlpha(setAlpha(IM_COL32_WHITE, 0.09f)), kRadius, 1.0f);

  // Escape (topmost modal only) and a mouse-down on the backdrop close it.
  const bool topmost = ImGui::GetTopMostPopupModal() == ImGui::GetCurrentWindow();
  // The caller may also clear *open from inside the body or footer.
  bool close = f.requestClose || !*f.open;
  if (topmost && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) close = true;
  if (topmost && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !f.panel.Contains(ImGui::GetIO().MousePos) &&
      ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem))
    close = true;
  if (close) {
    *f.open = false;
    ImGui::CloseCurrentPopup();
    requestRedraw();
  }
  ImGui::EndPopup();
  ImGui::PopStyleVar();  // Alpha
}

ConfirmResult confirmDialog(const std::string& title, const std::string& description, bool* open,
                            const std::string& confirmLabel, bool danger) {
  ConfirmResult result = ConfirmResult::None;
  if (!beginModal(title, open, ModalOptions{380.0f, nullptr})) return result;
  TextStyle desc = tokens().type.body;
  desc.color = tokens().textSecondary;
  desc.lineHeight = 1.55f;
  desc.wrap = true;
  text(description, desc);
  if (modalFooter()) {
    if (button(tr("common.cancel") + "##confirm-cancel", ButtonOptions{ButtonVariant::Ghost})) result = ConfirmResult::Cancelled;
    ImGui::SameLine(0, 8);
    if (button(confirmLabel + "##confirm-ok", ButtonOptions{danger ? ButtonVariant::Danger : ButtonVariant::Primary}))
      result = ConfirmResult::Confirmed;
  }
  if (result != ConfirmResult::None) *open = false;
  const bool wasOpen = *open;
  endModal();
  if (wasOpen && !*open && result == ConfirmResult::None) result = ConfirmResult::Cancelled;
  return result;
}

void closeStaleModals() {
  // A screen that stops calling beginModal while its popup is open would leave
  // an invisible modal blocking all input. Runs at the start of a frame and
  // closes any modal that was not drawn during the whole previous frame (modals
  // may be drawn after the screens, e.g. by the app).
  ImGuiContext& g = *ImGui::GetCurrentContext();
  const int frame = ImGui::GetFrameCount();
  for (auto& [id, st] : g_stored) {
    if (st.lastFrame < 0 || st.lastFrame >= frame - 1) continue;
    for (int i = 0; i < g.OpenPopupStack.Size; ++i) {
      if (g.OpenPopupStack[i].PopupId == id) {
        ImGui::ClosePopupToLevel(i, true);
        requestRedraw();
        break;
      }
    }
    st.lastFrame = -1;
  }
}

}  // namespace shiba::ui
