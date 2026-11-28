// A contact sheet of the models, drawn by the game's own renderer and
// light, so a model can be judged as it will look in a ride:
//   trainer --shot out.png --view models [--model pine_0,cow,rider,mtb] [--yaw D] [--pitch D]
#pragma once
#include <string>

#include "renderer.h"

// Draws the named models (comma separated; "rider" and "mtb" are the riders on
// their bikes; empty for the whole set) standing in a row on a lawn, and saves
// the frame to `out`. Needs the window, the renderer and preloadParts().
void modelSheet(Renderer& renderer, const std::string& models, float yawDeg, float pitchDeg, float zoom,
                const std::string& out);
