#include "sound.h"

#include <atomic>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <memory>
#include <thread>

#include "paths.h"
#include "raylib.h"

namespace sound {
namespace {
std::unique_ptr<sfx::Engine> g;
AudioStream stream{};
bool on = false;
std::thread loader;

// On the audio device's own thread.
void fill(void* buffer, unsigned int frames) {
  if (g) g->render(static_cast<float*>(buffer), int(frames));
}
}  // namespace

std::shared_ptr<const sfx::Recording> loadRecording(const std::string& path) {
  if (!std::filesystem::exists(path)) return nullptr;
  Wave w = LoadWave(path.c_str());
  if (w.frameCount == 0 || !w.data) {
    UnloadWave(w);
    return nullptr;
  }
  // The files are made at the engine's rate (tools/sounds); convert anything else.
  if (w.sampleRate != unsigned(sfx::kRate) || w.sampleSize != 16 || w.channels != 2) WaveFormat(&w, sfx::kRate, 16, 2);
  auto rec = std::make_shared<sfx::Recording>();
  const auto* p = static_cast<const int16_t*>(w.data);
  rec->lr.assign(p, p + size_t(w.frameCount) * 2);
  UnloadWave(w);
  return rec;
}

int loadRecordings(sfx::Engine& e, const std::string& dir) {
  int n = 0;
  for (int i = 0; i < int(sfx::Rec::Count); i++) {
    auto r = sfx::Rec(i);
    if (auto rec = loadRecording(dir + "/" + sfx::recName(r) + ".ogg")) e.setRecording(r, std::move(rec)), n++;
  }
  return n;
}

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
  // Until each recording is in, its part is made in code.
  loader = std::thread([e = g.get()] {
    int n = loadRecordings(*e, dataRoot() + "/assets/sounds");
    std::printf("sound: %d recordings loaded\n", n);
  });
  return true;
}

void stop() {
  if (!on) return;
  if (loader.joinable()) loader.join();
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
