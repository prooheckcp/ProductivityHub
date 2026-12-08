#include "alarm_sound.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <thread>
#include <vector>

namespace shiba::ui {
namespace {

constexpr double kNoteStarts[] = {0.0, 0.45, 0.9};  // shell.beep() x3, 450 ms apart
constexpr double kNoteLength = 0.30;
constexpr double kTotal = 0.9 + kNoteLength + 0.05;
constexpr double kPi = 3.14159265358979323846;

std::atomic<bool> g_playing{false};

}  // namespace

int alarmSoundSampleCount(int sampleRate) { return static_cast<int>(kTotal * sampleRate); }

float alarmSoundSample(int index, int sampleRate) {
  const double t = static_cast<double>(index) / sampleRate;
  double v = 0.0;
  for (double start : kNoteStarts) {
    const double u = t - start;
    if (u < 0.0 || u >= kNoteLength) continue;
    // A soft bell: A5 plus a quieter fifth above, 5 ms attack, exponential decay.
    const double attack = std::min(1.0, u / 0.005);
    const double env = attack * std::exp(-u * 9.0);
    v += env * (0.6 * std::sin(2.0 * kPi * 880.0 * u) + 0.25 * std::sin(2.0 * kPi * 1318.5 * u));
  }
  return static_cast<float>(v * 0.5);
}

void playAlarmSound() {
  if (g_playing.exchange(true)) return;
  std::thread([] {
    constexpr int kRate = 48000;
    const int n = alarmSoundSampleCount(kRate);
    std::vector<float> samples(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) samples[static_cast<size_t>(i)] = alarmSoundSample(i, kRate);
    // The audio subsystem is opened only for the chime and closed after it.
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
      std::fprintf(stderr, "[alarm] no audio: %s\n", SDL_GetError());
      g_playing = false;
      return;
    }
    const SDL_AudioSpec spec{SDL_AUDIO_F32, 1, kRate};
    SDL_AudioStream* stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    if (stream != nullptr) {
      SDL_PutAudioStreamData(stream, samples.data(), static_cast<int>(samples.size() * sizeof(float)));
      SDL_FlushAudioStream(stream);
      SDL_ResumeAudioStreamDevice(stream);
      std::this_thread::sleep_for(std::chrono::milliseconds(static_cast<int>(kTotal * 1000.0) + 150));
      SDL_DestroyAudioStream(stream);
    } else {
      std::fprintf(stderr, "[alarm] no audio device: %s\n", SDL_GetError());
    }
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    g_playing = false;
  }).detach();
}

}  // namespace shiba::ui
