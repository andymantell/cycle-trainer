// Where the game finds its files. A release is a folder holding the
// executable beside assets/, shaders/ and courses/; a build in build/ uses
// the source tree it was built from.
#pragma once
#include <string>

// The executable's own path, symlinks resolved ("" if unknown).
std::string exePath();
// The folder holding assets/, shaders/ and courses/.
std::string dataRoot();
// The version the build was given (TRAINER_VERSION), "dev" if none.
const char* trainerVersion();
