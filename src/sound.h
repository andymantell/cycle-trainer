// Plays the sound engine (synth.h) through raylib's audio device, and loads
// its recordings (assets/sounds/*.ogg) on a thread of their own so the game
// starts without waiting for them. If there is no sound card, or start()
// isn't called (screenshots), everything here quietly does nothing.
#pragma once
#include <memory>
#include <string>

#include "synth.h"

namespace sound {

// One recording, decoded to the engine's rate in stereo; null if it can't be read.
std::shared_ptr<const sfx::Recording> loadRecording(const std::string& path);
// Every recording in `dir` the engine knows of, handed to it; how many there were.
int loadRecordings(sfx::Engine& e, const std::string& dir);

bool start(const sfx::Mix& mix);  // false if there's no audio device
void stop();
bool running();
void scene(const sfx::Scene& s);
void mix(const sfx::Mix& m);
void cue(sfx::Cue c);

}  // namespace sound
