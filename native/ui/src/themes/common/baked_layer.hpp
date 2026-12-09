// A static drawing baked into a texture once per size and drawn as one quad.
//
// Shared by both scene families: draw with scene::Painter (themes/a) or
// themes_b::Canvas (themes/b) in the build callback. Built on themes_b::Layer's
// CPU rasteriser (premultiplied source-over at the window's pixel density), so
// it looks exactly like the live shapes, but costs a single textured quad per
// frame instead of re-tessellating (or replaying) thousands of vertices.
// Prefer it to scene::StaticLayer for anything large and full-screen.
#pragma once

#include <imgui.h>

#include "themes/b/canvas.hpp"
#include "themes/common/scene_kit.hpp"

namespace shiba::ui::scene {

class BakedLayer {
 public:
  // `build(Painter&)` draws in layer coordinates ((0,0) = scene top-left); it is
  // only called when the bake is missing, the size changed or the pixel density
  // changed. `alpha` scales the whole layer like a canvas globalAlpha blit.
  template <class Build>
  void draw(ImDrawList* dl, ImVec2 origin, float width, float height, float alpha, Build&& build) {
    if (!layer_.valid() || width != w_ || height != h_) {
      themes_b::Canvas& cv = layer_.beginRecord();
      Painter p(cv.drawList());
      p.afterEmit = [](void* l) { static_cast<themes_b::Layer*>(l)->checkFlush(); };
      p.afterEmitUser = &layer_;
      build(p);
      layer_.endRecordBaked(ImVec4(0, 0, width, height));
      w_ = width;
      h_ = height;
    }
    layer_.blit(dl, themes_b::Mat2D{1, 0, 0, 1, origin.x, origin.y}, alpha);
  }
  void invalidate() { layer_.invalidate(); }

 private:
  themes_b::Layer layer_;
  float w_ = -1, h_ = -1;
};

}  // namespace shiba::ui::scene
