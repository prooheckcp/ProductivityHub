#include "pdf.hpp"

#include <fpdfview.h>
#include <imgui_internal.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <map>
#include <set>
#include <vector>

#include "files.hpp"
#include "shiba/core/main_queue.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/fonts.hpp"
#include "shiba/ui/icons.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/text.hpp"
#include "shiba/ui/theme.hpp"
#include "worker.hpp"

namespace shiba::ui::rich {
namespace {

Worker& pdfWorker() {
  static Worker w;
  return w;
}

// Runs a PDFium job: on the worker normally, inline in screenshot mode (one
// capture must see the final pages; nothing else touches PDFium then).
void runPdfJob(std::function<void()> job) {
  if (screenshotMode()) job();
  else pdfWorker().post(std::move(job));
}

void ensureLibrary() {
  static bool initialised = false;
  if (initialised) return;
  FPDF_LIBRARY_CONFIG config{};
  config.version = 2;
  FPDF_InitLibraryWithConfig(&config);
  initialised = true;
}

// The open document; closed on the PDFium thread when the last owner lets go.
struct DocHandle {
  std::atomic<FPDF_DOCUMENT> doc{nullptr};
  ~DocHandle() {
    FPDF_DOCUMENT d = doc.exchange(nullptr);
    if (d != nullptr) runPdfJob([d] { FPDF_CloseDocument(d); });
  }
};

struct PageTex {
  std::shared_ptr<Texture> tex;
  int pixelWidth = 0;
};

constexpr float kBarH = 40.0f;
constexpr float kMargin = 16.0f;  // around pages
constexpr float kGap = 10.0f;     // between pages

}  // namespace

struct PdfView::State {
  std::string storedPath;
  enum class Status { Loading, Ready, Error } status = Status::Loading;
  std::shared_ptr<DocHandle> handle = std::make_shared<DocHandle>();
  std::vector<ImVec2> pageSizes;  // points
  std::map<int, PageTex> pages;
  std::set<std::pair<int, int>> pending;  // (page, pixelWidth) requested
  float zoom = 1.0f;                      // 1 = fit width
  int currentPage = 1;
};

PdfView::PdfView(std::string storedPath) : state_(std::make_shared<State>()) {
  state_->storedPath = std::move(storedPath);
  const std::string path = resolveStoredPath(state_->storedPath);
  if (path.empty()) {
    state_->status = State::Status::Error;
    return;
  }
  std::weak_ptr<State> weak = state_;
  std::shared_ptr<DocHandle> handle = state_->handle;
  runPdfJob([weak, handle, path] {
    ensureLibrary();
    FPDF_DOCUMENT doc = FPDF_LoadDocument(path.c_str(), nullptr);
    std::vector<ImVec2> sizes;
    if (doc != nullptr) {
      const int n = FPDF_GetPageCount(doc);
      for (int i = 0; i < n; ++i) {
        FS_SIZEF sz{};
        if (FPDF_GetPageSizeByIndexF(doc, i, &sz)) sizes.emplace_back(sz.width, sz.height);
        else sizes.emplace_back(612.0f, 792.0f);
      }
      handle->doc = doc;
    }
    core::MainQueue::instance().post([weak, ok = doc != nullptr, sizes = std::move(sizes)] {
      auto s = weak.lock();
      if (!s) return;
      s->status = ok && !sizes.empty() ? State::Status::Ready : State::Status::Error;
      s->pageSizes = sizes;
      requestRedraw();
    });
  });
}

PdfView::~PdfView() = default;

const std::string& PdfView::path() const { return state_->storedPath; }

void PdfView::draw(const char* idStr, float height, bool roundTop) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return;
  State& s = *state_;
  const Tokens& t = tokens();
  ImGui::PushID(idStr);
  const float width = ImGui::GetContentRegionAvail().x;
  const ImVec2 o = window->DC.CursorPos;
  ImDrawList* dl = window->DrawList;

  // Toolbar: a quiet strip on the block's glass (subtle fill + hairline); the
  // page column below is a slightly deeper well so the white pages stand out.
  const ImU32 barBg = t.fillSubtle, viewerBg = t.fillPressed, white = t.textPrimary;
  const float r = std::max(0.0f, t.radiusSm - 1.0f);  // sits inside a radiusSm box with a 1px border
  dl->AddRectFilled(o, ImVec2(o.x + width, o.y + kBarH), barBg, roundTop ? r : 0.0f, roundTop ? ImDrawFlags_RoundTop : 0);
  dl->AddRectFilled(ImVec2(o.x, o.y + kBarH), ImVec2(o.x + width, o.y + height), viewerBg, r, ImDrawFlags_RoundBottom);
  dl->AddLine(ImVec2(o.x, o.y + kBarH - 0.5f), ImVec2(o.x + width, o.y + kBarH - 0.5f), t.hairline);
  const int pageCount = static_cast<int>(s.pageSizes.size());
  TextStyle barText{12.5f, 550, t.textSecondary, 1.5f};
  barText.tabular = true;
  if (s.status == State::Status::Ready)
    drawText(dl, ImVec2(o.x + 14, o.y + (kBarH - 18.75f) * 0.5f),
             std::to_string(s.currentPage) + " / " + std::to_string(pageCount), barText);
  auto barButton = [&](const char* bid, float x, const char* label, float w) {
    ImGui::SetCursorScreenPos(ImVec2(x, o.y + 6));
    const bool clicked = ImGui::InvisibleButton(bid, ImVec2(w, kBarH - 12));
    const bool hov = ImGui::IsItemHovered();
    if (hov) {
      dl->AddRectFilled(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), t.fillHover, t.radiusSm);
      ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    }
    const float tw = textSize(label, 15.0f, 500).x;
    drawText(dl, ImVec2(x + (w - tw) * 0.5f, o.y + 6 + (kBarH - 12 - 22.5f) * 0.5f), label, TextStyle{15.0f, 500, white, 1.5f});
    return clicked;
  };
  const float cx = o.x + width * 0.5f;
  if (barButton("##zout", cx - 70, "\xE2\x88\x92", 28)) s.zoom = std::max(0.25f, s.zoom - 0.25f);
  {
    const std::string pct = std::to_string(static_cast<int>(std::round(s.zoom * 100))) + "%";
    const float tw = textSize(pct, 12.5f, 550).x;
    dl->AddRectFilled(ImVec2(cx - 36, o.y + 9), ImVec2(cx + 36, o.y + kBarH - 9), t.inputBg, t.radiusXs);
    dl->AddRect(ImVec2(cx - 36, o.y + 9), ImVec2(cx + 36, o.y + kBarH - 9), t.inputBorder, t.radiusXs, 1.0f);
    drawText(dl, ImVec2(cx - tw * 0.5f, o.y + (kBarH - 18.75f) * 0.5f), pct, barText);
  }
  if (barButton("##zin", cx + 42, "+", 28)) s.zoom = std::min(4.0f, s.zoom + 0.25f);
  {
    ImGui::SetCursorScreenPos(ImVec2(o.x + width - 14 - 28, o.y + 6));
    if (ImGui::InvisibleButton("##fit", ImVec2(28, kBarH - 12))) s.zoom = 1.0f;
    if (ImGui::IsItemHovered()) {
      dl->AddRectFilled(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), t.fillHover, t.radiusSm);
      ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
      ImGui::SetTooltip("Fit to width");
    }
    // a "fit width" glyph: two arrows in a box
    const ImVec2 c(o.x + width - 14 - 14, o.y + kBarH * 0.5f);
    dl->AddRect(ImVec2(c.x - 8, c.y - 6), ImVec2(c.x + 8, c.y + 6), white, 1.5f, 1.5f);
    dl->AddLine(ImVec2(c.x - 5, c.y), ImVec2(c.x + 5, c.y), white, 1.5f);
  }

  // Scrolling page column.
  const float bodyH = std::max(40.0f, height - kBarH);
  ImGui::SetCursorScreenPos(ImVec2(o.x, o.y + kBarH));
  ImGui::PushStyleColor(ImGuiCol_ChildBg, 0);  // the well is drawn above, with rounded corners
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::BeginChild("##pages", ImVec2(width, bodyH), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
  ImGui::PopStyleVar();
  ImGuiWindow* child = ImGui::GetCurrentWindow();
  ImDrawList* cdl = child->DrawList;
  if (s.status != State::Status::Ready) {
    const char* msg = s.status == State::Status::Loading ? "Loading\xE2\x80\xA6" : "This PDF could not be opened.";
    const float tw = textSize(msg, 13.0f, 500).x;
    drawText(cdl, ImVec2(o.x + (width - tw) * 0.5f, o.y + kBarH + bodyH * 0.5f - 10), msg, TextStyle{13.0f, 500, t.textSecondary, 1.5f});
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::SetCursorScreenPos(o);
    ImGui::Dummy(ImVec2(width, height));
    ImGui::PopID();
    return;
  }
  // Ctrl / Cmd + wheel zooms.
  if (ImGui::IsWindowHovered() && (ImGui::GetIO().KeyCtrl || ImGui::GetIO().KeySuper) && ImGui::GetIO().MouseWheel != 0) {
    s.zoom = std::clamp(s.zoom * (ImGui::GetIO().MouseWheel > 0 ? 1.1f : 1 / 1.1f), 0.25f, 4.0f);
    child->Flags |= ImGuiWindowFlags_NoScrollWithMouse;
  } else {
    child->Flags &= ~ImGuiWindowFlags_NoScrollWithMouse;
  }
  const float viewW = child->InnerRect.GetWidth();
  const float baseW = std::max(50.0f, viewW - 2 * kMargin);
  const float pageW = std::floor(baseW * s.zoom);
  const float scrollY = ImGui::GetScrollY();
  const ImVec2 origin = ImGui::GetCursorScreenPos();
  const float fb = ImGui::GetIO().DisplayFramebufferScale.x;
  // Pixel width bucketed to 64 px so small resizes don't re-render.
  const int wantPx = std::max(64, static_cast<int>(std::ceil(pageW * fb / 64.0f)) * 64);
  float y = kMargin;
  int firstVisible = -1, lastVisible = -1;
  std::vector<float> tops(pageCount);
  for (int i = 0; i < pageCount; ++i) {
    tops[i] = y;
    const float ph = std::floor(pageW * s.pageSizes[i].y / std::max(1.0f, s.pageSizes[i].x));
    if (y + ph >= scrollY && y <= scrollY + bodyH) {
      if (firstVisible < 0) firstVisible = i;
      lastVisible = i;
    }
    y += ph + kGap;
  }
  const float totalH = y - kGap + kMargin;
  if (firstVisible >= 0) {
    // Page indicator: the page covering the middle of the view.
    for (int i = firstVisible; i <= lastVisible; ++i)
      if (tops[i] <= scrollY + bodyH * 0.5f) s.currentPage = i + 1;
    const int from = std::max(0, firstVisible - 1), to = std::min(pageCount - 1, lastVisible + 1);
    for (int i = from; i <= to; ++i) {
      PageTex& pt = s.pages[i];
      const bool fresh = pt.tex && std::abs(pt.pixelWidth - wantPx) <= wantPx / 8;
      if (fresh || s.pending.count({i, wantPx})) continue;
      s.pending.insert({i, wantPx});
      std::weak_ptr<State> weak = state_;
      std::shared_ptr<DocHandle> handle = s.handle;
      const ImVec2 size = s.pageSizes[i];
      runPdfJob([weak, handle, i, wantPx, size] {
        FPDF_DOCUMENT doc = handle->doc.load();
        if (doc == nullptr || weak.expired()) return;
        const int w = wantPx;
        const int h = std::max(1, static_cast<int>(std::round(w * size.y / std::max(1.0f, size.x))));
        std::vector<unsigned char> rgba;
        if (FPDF_PAGE page = FPDF_LoadPage(doc, i)) {
          if (FPDF_BITMAP bmp = FPDFBitmap_Create(w, h, 1)) {
            FPDFBitmap_FillRect(bmp, 0, 0, w, h, 0xFFFFFFFF);
            FPDF_RenderPageBitmap(bmp, page, 0, 0, w, h, 0, FPDF_ANNOT | FPDF_REVERSE_BYTE_ORDER);
            const auto* buf = static_cast<const unsigned char*>(FPDFBitmap_GetBuffer(bmp));
            const int stride = FPDFBitmap_GetStride(bmp);
            rgba.resize(static_cast<size_t>(w) * h * 4);
            for (int row = 0; row < h; ++row) std::memcpy(&rgba[static_cast<size_t>(row) * w * 4], buf + static_cast<size_t>(row) * stride, static_cast<size_t>(w) * 4);
            FPDFBitmap_Destroy(bmp);
          }
          FPDF_ClosePage(page);
        }
        core::MainQueue::instance().post([weak, i, w, h, rgba = std::move(rgba)] {
          auto st = weak.lock();
          if (!st) return;
          st->pending.erase({i, w});
          if (rgba.empty()) return;
          PageTex& pt = st->pages[i];
          pt.tex = Texture::fromRGBA(w, h, rgba.data());
          pt.pixelWidth = w;
          requestRedraw();
        });
      });
    }
    // Drop textures far from view.
    for (auto it = s.pages.begin(); it != s.pages.end();) {
      if (it->first < firstVisible - 3 || it->first > lastVisible + 3) it = s.pages.erase(it);
      else ++it;
    }
  }
  const float contentW = std::max(viewW, pageW + 2 * kMargin);
  const float left = std::floor((contentW - pageW) * 0.5f);
  for (int i = std::max(0, firstVisible); i >= 0 && i <= lastVisible; ++i) {
    const float ph = std::floor(pageW * s.pageSizes[i].y / std::max(1.0f, s.pageSizes[i].x));
    const ImVec2 a(origin.x + left, origin.y + tops[i]), b(a.x + pageW, a.y + ph);
    drawShadow(cdl, a, b, 2.0f, t.glassShadowNear);
    drawShadow(cdl, a, b, 2.0f, t.glassShadowFar);
    cdl->AddRectFilled(a, b, IM_COL32_WHITE, 2.0f);  // paper stays white
    auto it = s.pages.find(i);
    if (it != s.pages.end() && it->second.tex) drawImage(cdl, *it->second.tex, a, b, ImageFit::Fill);
  }
  ImGui::Dummy(ImVec2(contentW, totalH));
  ImGui::EndChild();
  ImGui::PopStyleColor();
  ImGui::SetCursorScreenPos(o);
  ImGui::Dummy(ImVec2(width, height));
  (void)t;
  ImGui::PopID();
}

}  // namespace shiba::ui::rich
