#include "audio.hpp"

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#pragma GCC diagnostic ignored "-Wunused-function"
#elif defined(_MSC_VER)
#pragma warning(push, 0)
#endif
// Every miniaudio function is static to this file (same trick as
// engine_glue/alarm_sound.cpp), so the two implementations cannot clash.
#define MA_API static
#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#include <miniaudio.h>
#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#elif defined(_MSC_VER)
#pragma warning(pop)
#endif

#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "files.hpp"
#include "shiba/core/main_queue.hpp"
#include "shiba/ui/draw.hpp"
#include "shiba/ui/icons.hpp"
#include "shiba/ui/redraw.hpp"
#include "shiba/ui/text.hpp"
#include "shiba/ui/theme.hpp"
#include "worker.hpp"

namespace shiba::ui::rich {
namespace {

ma_engine* engine() {
  static ma_engine e;
  static bool tried = false, ok = false;
  if (!tried) {
    tried = true;
    ok = ma_engine_init(nullptr, &e) == MA_SUCCESS;
  }
  return ok ? &e : nullptr;
}

Worker& probeWorker() {
  static Worker w;
  return w;
}

std::string clock(double seconds) {
  if (!(seconds >= 0)) seconds = 0;
  const int s = static_cast<int>(seconds);
  char buf[32];
  if (s >= 3600) std::snprintf(buf, sizeof buf, "%d:%02d:%02d", s / 3600, (s / 60) % 60, s % 60);
  else std::snprintf(buf, sizeof buf, "%d:%02d", s / 60, s % 60);
  return buf;
}

}  // namespace

struct AudioPlayer::Impl {
  std::string storedPath;
  std::string path;
  std::shared_ptr<double> duration = std::make_shared<double>(-1.0);  // seconds, probed on a worker
  ma_sound sound{};
  bool soundReady = false;
  bool failed = false;

  bool ensureSound() {
    if (soundReady) return true;
    if (failed || path.empty() || screenshotMode()) return false;
    ma_engine* e = engine();
    if (e == nullptr || ma_sound_init_from_file(e, path.c_str(), MA_SOUND_FLAG_NO_SPATIALIZATION, nullptr, nullptr,
                                                &sound) != MA_SUCCESS) {
      failed = true;
      return false;
    }
    soundReady = true;
    float len = 0;
    if (ma_sound_get_length_in_seconds(&sound, &len) == MA_SUCCESS) *duration = len;
    return true;
  }
};

AudioPlayer::AudioPlayer(std::string storedPath) : impl_(std::make_unique<Impl>()) {
  impl_->storedPath = std::move(storedPath);
  impl_->path = resolveStoredPath(impl_->storedPath);
  if (impl_->path.empty()) return;
  std::weak_ptr<double> weak = impl_->duration;
  const std::string path = impl_->path;
  probeWorker().post([weak, path] {
    ma_decoder dec;
    double secs = 0;
    if (ma_decoder_init_file(path.c_str(), nullptr, &dec) == MA_SUCCESS) {
      ma_uint64 frames = 0;
      if (ma_decoder_get_length_in_pcm_frames(&dec, &frames) == MA_SUCCESS && dec.outputSampleRate > 0)
        secs = static_cast<double>(frames) / dec.outputSampleRate;
      ma_decoder_uninit(&dec);
    }
    core::MainQueue::instance().post([weak, secs] {
      if (auto d = weak.lock(); d && *d < 0) *d = secs;
      requestRedraw();
    });
  });
}

AudioPlayer::~AudioPlayer() {
  if (impl_->soundReady) ma_sound_uninit(&impl_->sound);
}

const std::string& AudioPlayer::path() const { return impl_->storedPath; }

void AudioPlayer::stop() {
  if (impl_->soundReady) ma_sound_stop(&impl_->sound);
}

void AudioPlayer::draw(const char* idStr) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  if (window->SkipItems) return;
  Impl& m = *impl_;
  ImGui::PushID(idStr);
  const float width = ImGui::GetContentRegionAvail().x;
  const float h = 54.0f;
  const ImVec2 o = window->DC.CursorPos;
  ImDrawList* dl = window->DrawList;
  // Media controls: a sunken pill on the block's glass, accent progress.
  const Tokens& t = tokens();
  const ImU32 bg = t.inputBg, fg = t.textPrimary, track = t.fillPressed;
  dl->AddRectFilled(o, ImVec2(o.x + width, o.y + h), bg, h * 0.5f);
  dl->AddRect(o, ImVec2(o.x + width, o.y + h), t.inputBorder, h * 0.5f, 1.0f);

  const bool playing = m.soundReady && ma_sound_is_playing(&m.sound);
  double pos = 0;
  if (m.soundReady) {
    float c = 0;
    if (ma_sound_get_cursor_in_seconds(&m.sound, &c) == MA_SUCCESS) pos = c;
  }
  const double dur = std::max(0.0, *m.duration);

  // Play / pause
  ImGui::SetCursorScreenPos(ImVec2(o.x + 10, o.y + 11));
  const bool disabled = m.path.empty() || m.failed;
  if (ImGui::InvisibleButton("##play", ImVec2(32, 32)) && !disabled) {
    if (playing) {
      ma_sound_stop(&m.sound);
    } else if (m.ensureSound()) {
      if (ma_sound_at_end(&m.sound)) ma_sound_seek_to_pcm_frame(&m.sound, 0);
      ma_sound_start(&m.sound);
    }
    requestRedraw();
  }
  const bool hov = ImGui::IsItemHovered();
  if (hov && !disabled) {
    dl->AddCircleFilled(ImVec2(o.x + 26, o.y + 27), 16, t.fillHover);
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  }
  drawIcon(dl, playing ? IconId::Pause : IconId::Play, ImVec2(o.x + 18, o.y + 19), 16.0f, disabled ? t.textTertiary : fg);

  // Time
  const std::string time = clock(pos) + " / " + clock(dur);
  TextStyle timeStyle = t.type.secondary;
  timeStyle.tabular = true;
  const float tw = drawText(dl, ImVec2(o.x + 50, std::round(o.y + (h - lineBox(timeStyle)) * 0.5f)), time, timeStyle);

  // Seek bar
  const float x0 = o.x + 50 + tw + 16, x1 = o.x + width - 22;
  if (x1 > x0 + 20) {
    const float cy = o.y + h * 0.5f;
    ImGui::SetCursorScreenPos(ImVec2(x0 - 6, cy - 10));
    ImGui::InvisibleButton("##seek", ImVec2(x1 - x0 + 12, 20));
    const float frac = dur > 0 ? static_cast<float>(std::clamp(pos / dur, 0.0, 1.0)) : 0.0f;
    if (ImGui::IsItemActive() && dur > 0 && m.ensureSound()) {
      const float f = std::clamp((ImGui::GetIO().MousePos.x - x0) / (x1 - x0), 0.0f, 1.0f);
      ma_uint32 rate = 0;
      ma_sound_get_data_format(&m.sound, nullptr, nullptr, &rate, nullptr, 0);
      ma_sound_seek_to_pcm_frame(&m.sound, static_cast<ma_uint64>(f * dur * rate));
      requestRedraw();
    }
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    dl->AddRectFilled(ImVec2(x0, cy - 2), ImVec2(x1, cy + 2), track, 2.0f);
    if (frac > 0) fillAccentSheen(dl, ImVec2(x0, cy - 2), ImVec2(x0 + (x1 - x0) * frac, cy + 2), 2.0f);
    const ImVec2 knob(x0 + (x1 - x0) * frac, cy);
    dl->AddCircleFilled(ImVec2(knob.x, knob.y + 1), 7.0f, t.glassShadowNear.color);
    dl->AddCircleFilled(knob, 6.0f, IM_COL32_WHITE);
    dl->AddCircle(knob, 6.0f, t.inputBorder, 0, 1.0f);
  }
  if (playing) requestRedrawIn(250);

  ImGui::SetCursorScreenPos(o);
  ImGui::Dummy(ImVec2(width, h));
  ImGui::PopID();
}

}  // namespace shiba::ui::rich
