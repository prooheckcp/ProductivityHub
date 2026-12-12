#include "shiba/ui/flags.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iterator>
#include <memory>
#include <string>

#include "shiba/ui/icons.hpp"
#include "shiba/ui/memory_trim.hpp"
#include "shiba/ui/theme.hpp"

namespace shiba::ui {
namespace {

constexpr std::string_view kCodes[] = {
#include "flags_data.inc"
};
constexpr int kCols = 16, kCellW = 44, kCellH = 34, kPad = 2;  // ui/tools/make_flags.m

int indexOf(std::string_view iso2) {
  if (iso2.size() != 2) return -1;
  const char code[2] = {static_cast<char>(std::tolower(static_cast<unsigned char>(iso2[0]))),
                        static_cast<char>(std::tolower(static_cast<unsigned char>(iso2[1])))};
  const auto it = std::lower_bound(std::begin(kCodes), std::end(kCodes), std::string_view(code, 2));
  return it != std::end(kCodes) && *it == std::string_view(code, 2) ? static_cast<int>(it - std::begin(kCodes)) : -1;
}

const Texture* sheet() {
  static std::shared_ptr<Texture> tex;
  static bool tried = false;
  if (!tried) {
    tried = true;
    tex = Texture::fromFile(assetsDir() + "/images/flags.png");
    static const bool registered = (onMemoryTrim([] {
                                      tex.reset();
                                      tried = false;
                                    }),
                                    true);
    (void)registered;
  }
  return tex.get();
}

}  // namespace

bool hasFlag(std::string_view iso2) { return indexOf(iso2) >= 0; }

bool drawFlag(ImDrawList* dl, std::string_view iso2, ImVec2 pos, float alpha) {
  const int i = indexOf(iso2);
  const Texture* tex = i >= 0 ? sheet() : nullptr;
  if (tex == nullptr) return false;
  const float d = std::max(1.0f, ImGui::GetIO().DisplayFramebufferScale.x);
  pos = ImVec2(std::round(pos.x * d) / d, std::round(pos.y * d) / d);
  const ImVec2 max(pos.x + kFlagW, pos.y + kFlagH);
  const ImVec2 size = tex->size();
  const float x = static_cast<float>((i % kCols) * kCellW + kPad), y = static_cast<float>((i / kCols) * kCellH + kPad);
  dl->AddImageRounded(tex->ref(), pos, max, ImVec2(x / size.x, y / size.y),
                      ImVec2((x + kCellW - 2 * kPad) / size.x, (y + kCellH - 2 * kPad) / size.y),
                      withAlpha(IM_COL32_WHITE, alpha), 3.0f);
  dl->AddRect(pos, max, withAlpha(tokens().dark ? IM_COL32(255, 255, 255, 38) : IM_COL32(0, 0, 0, 38), alpha), 3.0f, 1.0f);
  return true;
}

}  // namespace shiba::ui
