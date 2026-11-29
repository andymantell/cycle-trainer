// What the road passes through on a stage, so that no two stages (or two
// kilometres of one) are the same sort of place. Along the road, stretches
// of a few hundred metres each have a setting: a balcony road cut across a
// hillside (the land up on one side, falling away on the other), a gorge
// between walls, a ridge with the land dropping away on both sides, woods
// right up to the verge, or a village street. Between them the road is in
// open country as before. Here and there a stream runs down a gully across
// the road's line and the road goes over it on a bridge.
//
// The stage as a whole varies too: some sit in a closed valley with
// mountains all round, others have mountains on one side and open country
// to the horizon on the other, and the hills are bigger on some.
//
// Which settings a stage gets depends on its biome (slot canyons in the red
// rock, corniches and causeways by the sea, ridge roads in Tuscany) and its
// seed. Plain maths on the road: no GL, safe on a worker thread.
#pragma once
#include <vector>

#include "course.h"
#include "road.h"

enum class Setting { Open, Balcony, Gorge, Ridge, Woods, Village };
constexpr int kSettings = 6;
const char* settingName(Setting s);

struct Stretch {
  Setting kind = Setting::Open;
  float from = 0, to = 0;  // course distance
  int side = 1;            // balcony: the uphill side; gorge: the taller wall (+1 right, -1 left)
  float size = 1;          // how big its landform is, about 0.7 to 1.3
};

// A stream's gully across the road, and the bridge over it.
struct Bridge {
  float at = 0;            // where the stream passes under the road
  float from = 0, to = 0;  // the deck: the road has no ground under it between these
  Vector3 centre{};        // on the road at `at`
  Vector3 dir{};           // unit, horizontal: the way the stream runs
  float depth = 8;         // the stream's bed below the land beside it (and the road at the crossing)
  float half = 16;         // half the gully's width at the top
  float bed = 4;           // half the width of its flat bed
  float up = 200, down = 200;  // how far up and down stream the gully goes before it has faded out

  // For a point on the map: how far along the stream it is from the
  // crossing (downstream positive) and how far off the stream's line.
  void locate(float x, float z, float* along, float* across) const;
  // How much of the gully is there at `along` (1 by the road, 0 past its ends).
  float presence(float along) const;
  // How far the gully lowers the land at a point (0 outside it).
  float cut(float x, float z) const;
};

struct Landform {
  std::vector<Stretch> stretches;  // in order, not overlapping
  std::vector<Bridge> bridges;
  // The stage as a whole: the mountains round the block are lower by
  // `open` (0..1) in the direction openDir (radians, atan2(z, x) from the
  // block's centre), and the hills between are scaled by `relief`.
  float open = 0, openDir = 0, relief = 1;

  // The stretch at s, or null on open road.
  const Stretch* at(float s) const;
  // How much of a setting there is at s: 1 inside one of its stretches,
  // easing to 0 over the 70 m at each end; `st` gets the stretch.
  float weight(Setting kind, float s, const Stretch** st = nullptr) const;
  // The bridge whose deck s is on (give or take `pad` metres), or null.
  const Bridge* bridgeAt(float s, float pad = 0) const;
  // How much lower the mountains are towards (dx, dz) from the block's centre: 1 none, down to 1 - open.
  float mountains(float dx, float dz) const;
};

// How often each setting turns up in a biome, relative to the others (0: never).
float settingWeight(BiomeId biome, Setting s);

// `cell` is the land's grid spacing: a gully is made wide enough to show on it.
Landform planLandform(const Course& c, const Road& road, float cell = 3);
