// An <audio controls> stand-in (Chromium's pill-shaped player): play / pause,
// "0:12 / 3:04", and a seek bar. Playback with miniaudio; the audio device only
// opens on the first Play (never in screenshot mode).
#pragma once

#include <memory>
#include <string>

namespace shiba::ui::rich {

class AudioPlayer {
 public:
  explicit AudioPlayer(std::string storedPath);
  ~AudioPlayer();
  AudioPlayer(const AudioPlayer&) = delete;
  AudioPlayer& operator=(const AudioPlayer&) = delete;

  const std::string& path() const;
  // 54px tall pill, all available width.
  void draw(const char* id);
  void stop();

  struct Impl;

 private:
  std::unique_ptr<Impl> impl_;
};

}  // namespace shiba::ui::rich
