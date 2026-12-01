// Everything that stands on the land: the road surface and its paint,
// trees, rocks, flowers, hamlets, cows, marmots, gantries where efforts
// start and end, and on a climb the km stones, fans, camper vans and the
// summit arch; merged into static tiles. Clouds are kept apart to drift.
// Building is CPU only (worker thread safe once parts are preloaded);
// upload() needs the GL context.
#pragma once
#include <map>
#include <string>
#include <vector>

#include "course.h"
#include "meshes.h"
#include "road.h"
#include "terrain.h"

// A long low model (a row of a crop, +X along it) laid on sloping ground:
// turned along dir (level, unit length) and tipped to the land's fall
// along its length (`half` metres each way) and across its width.
Matrix layAlong(const Terrain& t, Vector3 p, Vector3 dir, float half, float halfWidth);

struct Scenery {
  struct Cloud {
    int kind;
    Vector3 pos;
    float scale, yaw, speed;
  };
  std::vector<Tile> tiles;
  Mesh clouds[2]{};
  std::vector<Cloud> cloudList;
  TiledSoup soup{64, true};  // full detail and far stand-ins
  float nearReach = 0;       // full detail kept this far from the road (metres)
  struct Fall {
    Vector3 top, foot;
  };
  std::vector<Fall> falls;   // the waterfalls that come down by the road (rainforest)
  std::vector<Vector3> herds;  // where each herd of animals grazes (savanna)
  struct Shrine {
    Vector3 pos, toRoad;
    bool pagoda;
  };
  std::vector<Shrine> shrines;  // the temples and the pagoda (cherry blossom valley); trees keep clear of them
  std::map<std::string, int> placed;  // how many of each model stand on the stage (a "_far" twin counts as its own)
  // On a trail: the trees within a few metres of it (where each stands and
  // how far out it reaches below head height), and how many ferns, tufts,
  // stones and stumps crowd its edges.
  struct Tree {
    Vector3 pos;
    float girth;
  };
  std::vector<Tree> trees;
  int undergrowth = 0;

  void upload();
  void queueUpload(UploadQueue& q);  // the same, a tile at a time
  // (Both send the far layer only: Stage::streamNear sends full detail.)
  void unload();
};

// How wide a trail's worn line is (the pale dirt the tyres keep bare), and
// how close to its centre a tree's trunk and low branches may come: room
// for the handlebars and the ghost riding beside you.
constexpr float kTrailLine = 0.26f;
constexpr float kTrailClear = 0.95f;
// Half the width of an obstacle across a trail (see obstacle.h).
constexpr float kObstacleHalf = 0.7f;

// Full detail out from the road: always as far as the riding camera sees
// at its usual zoom (it draws tiles up to about 210 m from the road), then
// further while the stage's full detail stays inside the budget, up to as
// far as it sees zoomed all the way out (about 370 m). Past that, tiles
// have only their far stand-ins (see kLodDistance).
constexpr long kNearBudget = 2500000;
constexpr float kNearReachMin = 220;
constexpr float kNearReach = 380;

// Full detail is on the GPU only for the tiles within kStreamIn metres of
// the rider (in x and z): sent a few a frame as they come into range, and
// freed once they're kStreamOut behind. The riding camera draws tiles up
// to about 370 m from the rider, so they're there before they're needed.
constexpr float kStreamIn = 420;
constexpr float kStreamOut = 520;

// trim false keeps full detail everywhere (as before the budget), to compare.
// density: trees of the usual (the render quality's treeDensity); under 1
// it also thins the ground cover.
Scenery buildScenery(const Course& c, const Road& road, const Terrain& t, bool trim = true, float density = 1);
