// Plays the sound engine (synth.h) through raylib's audio device. If there
// is no sound card, or start() isn't called (screenshots), everything here
// quietly does nothing.
#pragma once
#include "synth.h"

namespace sound {

bool start(const sfx::Mix& mix);  // false if there's no audio device
void stop();
bool running();
void scene(const sfx::Scene& s);
void mix(const sfx::Mix& m);
void cue(sfx::Cue c);

}  // namespace sound
