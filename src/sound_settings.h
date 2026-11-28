// The sound volumes and mute, kept for the whole install (not per rider)
// in ~/.config/cycle-trainer/sound.json.
#pragma once
#include <string>

#include "synth.h"

// The defaults if there's no file or it can't be read; each level clamped to 0..1.
sfx::Mix loadSoundSettings(const std::string& dir);
bool saveSoundSettings(const std::string& dir, const sfx::Mix& m);
