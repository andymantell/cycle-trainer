// Everything that stands on the mountain: the road surface and its paint,
// trees, rocks, flowers, chalets, cows, marmots, the kilometre stones,
// hairpin barriers and the summit arch, merged into static tiles. Clouds
// are kept apart so they can drift.
#pragma once
#include <vector>

#include "course.h"
#include "meshes.h"
#include "road.h"
#include "terrain.h"

struct Scenery {
  std::vector<Tile> tiles;
  Mesh clouds[2];
  struct Cloud {
    int kind;
    Vector3 pos;
    float scale, yaw, speed;
  };
  std::vector<Cloud> cloudList;
};

Scenery buildScenery(const Course& c, const Road& road, const Terrain& t);
