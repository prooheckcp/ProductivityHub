// PDF viewing with PDFium (replaces Chromium's built-in viewer that the Electron
// app shows in an <iframe>). Every PDFium call runs on one worker thread
// (PDFium is not thread-safe); pages are rasterised at the on-screen pixel size
// into textures, only for the pages in or near the visible part of the scroll
// area, and dropped again when they scroll far away.
//
//   static rich::PdfView view(block.path);   // keep it alive while shown
//   view.draw("##pdf", 460.0f);
#pragma once

#include <memory>
#include <string>

namespace shiba::ui::rich {

class PdfView {
 public:
  explicit PdfView(std::string storedPath);
  ~PdfView();
  PdfView(const PdfView&) = delete;
  PdfView& operator=(const PdfView&) = delete;

  const std::string& path() const;
  // A dark toolbar (page count, zoom out / percent / zoom in / fit width) over a
  // scrolling column of pages, all available width x `height`.
  // `roundTop` false: the toolbar's top corners stay square (it sits under another bar).
  void draw(const char* id, float height, bool roundTop = true);

  struct State;

 private:
  std::shared_ptr<State> state_;
};

}  // namespace shiba::ui::rich
