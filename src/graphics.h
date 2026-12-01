// Render quality: Low, Medium and High presets, kept for the whole install
// (not per rider, since it is about the machine) in
// ~/.config/cycle-trainer/graphics.json. Medium is what the game has always
// drawn, tuned for the Dell (Intel HD 4000); Low is for when that struggles,
// High for a faster machine.
#pragma once
#include <string>
#include <vector>

enum class Quality { Low, Medium, High };
constexpr int kQualityCount = 3;

// What a preset changes. Medium's are the game's own constants.
struct GraphicsPreset {
  int shadowMap = 2048;           // shadow map size in texels
  float renderScale = 1;          // the 3D picture's resolution, of the screen's
  float lodScale = 1;             // how far out full detail is drawn, of kLodDistance / lodDistanceFor
  float streamScale = 1;          // how far round the rider full detail is kept on the GPU, of kStreamIn/Out
  float roadSceneryReach = 2500;  // from the road, scenery is drawn this far (kRoadSceneryReach)
  float roadFogEnd = 3200;        // and the haze has everything by here (roadDepth)
  float farShadowDistance = 1600;  // scenery further off casts no shadow (kFarShadowDistance)
  float treeDensity = 1;          // trees (and on Low, ground cover) of the usual; from the next stage built
  int msaa = 0;                   // antialiasing samples for the 3D picture (0: none, FXAA only)
};

GraphicsPreset presetFor(Quality q);
// The antialiasing samples to ask the card for: none below 2, and no more
// than it can do. The driver may still round up.
int msaaSamples(int wanted, int maxSamples);

const char* qualityName(Quality q);  // "Low", "Medium", "High"
// "low", "medium" or "high" (any case); false for anything else.
bool parseQuality(const std::string& s, Quality& out);

// What the Graphics screen sets, kept in graphics.json.
struct GraphicsSettings {
  Quality quality = Quality::Medium;
  // The land's shading: smooth rolling hills, or (false) the flat low-poly
  // facets the game was made with. From the next stage built; see Terrain.
  bool smooth = false;
};

// The defaults (Medium, flat) for anything missing or unreadable.
GraphicsSettings loadGraphicsSettings(const std::string& dir);
bool saveGraphicsSettings(const std::string& dir, const GraphicsSettings& g);

// The Graphics screen's rows. From the menus (G on the profiles screen):
// quality, hills, the benchmark, done. Over a ride (G while riding) the
// same but the benchmark, which is a ride of its own.
enum class GraphicsRow { Quality, Shading, Benchmark, Done };
std::vector<GraphicsRow> graphicsRows(bool midRide);
// The line under the rows: what changes now, and what later.
const char* graphicsNote(bool midRide);
