#include "sound.h"

#include <cstdio>
#include <ctime>
#include <memory>

#include "raylib.h"

namespace sound {
namespace {
std::unique_ptr<sfx::Engine> g;
AudioStream stream{};
bool on = false;

// On the audio device's own thread.
void fill(void* buffer, unsigned int frames) {
  if (g) g->render(static_cast<float*>(buffer), int(frames));
}
}  // namespace

bool start(const sfx::Mix& m) {
  if (on) return true;
  InitAudioDevice();
  if (!IsAudioDeviceReady()) {
    std::printf("sound: no audio device, playing silently\n");
    return false;
  }
  g = std::make_unique<sfx::Engine>(uint32_t(std::time(nullptr)));
  g->setMix(m);
  // About 23 ms a buffer: quick enough for menu blips, roomy enough not to stutter.
  SetAudioStreamBufferSizeDefault(512);
  stream = LoadAudioStream(sfx::kRate, 32, 2);
  SetAudioStreamCallback(stream, fill);
  PlayAudioStream(stream);
  on = true;
  return true;
}

void stop() {
  if (!on) return;
  StopAudioStream(stream);
  UnloadAudioStream(stream);
  CloseAudioDevice();
  g.reset();
  on = false;
}

bool running() { return on; }
void scene(const sfx::Scene& s) {
  if (g) g->setScene(s);
}
void mix(const sfx::Mix& m) {
  if (g) g->setMix(m);
}
void cue(sfx::Cue c) {
  if (g) g->cue(c);
}

}  // namespace sound
