// The alarm / countdown "ring" (clockWatcher.ts ringAlert). The Electron app
// had no sound asset: it called shell.beep() three times, 450 ms apart. The
// native app plays a generated two-tone chime with the same rhythm through SDL
// audio. (miniaudio's implementation lives in ui/src/rich/audio.cpp with
// static linkage, so it cannot be called from here; SDL is already linked.)
// The audio subsystem is opened only while the chime plays, so an idle app
// holds no audio resources.
#pragma once

namespace shiba::ui {

// Thread safe; returns immediately. A ring that starts while another is still
// playing is dropped (several alarms in the same second ring once).
void playAlarmSound();

// The chime as mono float samples at `sampleRate` (exposed for tests).
// Three 0.3 s notes starting at 0 s, 0.45 s and 0.9 s.
int alarmSoundSampleCount(int sampleRate);
float alarmSoundSample(int index, int sampleRate);

}  // namespace shiba::ui
