// Everything that stands on the land: the road surface and its paint,
// trees, rocks, flowers, hamlets, cows, marmots, gantries where efforts
// start and end, and on a climb the km stones, fans, camper vans and the
// summit arch; merged into static tiles. Clouds are kept apart to drift.
// Building is CPU only (worker thread safe once parts are preloaded);
// upload() needs the GL context.
#pragma once
#include <vector>

#include "course.h"
#include "meshes.h"
#include "road.h"
#include "terrain.h"

struct Scenery {
  struct Cloud {
    int kind;
    Vector3 pos;
    float scale, yaw, speed;
  };
  std::vector<Tile> tiles;
  Mesh clouds[2]{};
  std::vector<Cloud> cloudList;
  TiledSoup soup{64};

  void upload();
  void queueUpload(UploadQueue& q);  // the same, a tile at a time
  void unload();
};

Scenery buildScenery(const Course& c, const Road& road, const Terrain& t);
