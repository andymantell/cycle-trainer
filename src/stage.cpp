#include "stage.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <vector>

#include "biome.h"
#include "obstacle.h"
#include "paths.h"

void Stage::queueAll() {
  if (queued_) return;
  queued_ = true;
  terrain->queueUpload(queue_);
  scenery.queueUpload(queue_);
}

bool Stage::uploadSome(long budget) {
  if (uploaded) return true;
  queueAll();
  auto t0 = std::chrono::steady_clock::now();
  uploadVerts += queue_.run(budget);
  uploadFrames++;
  uploadWorstMs = std::max(uploadWorstMs, std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count());
  uploaded = queue_.done();
  return uploaded;
}

void Stage::upload() { uploadSome(0); }

long Stage::streamNear(Vector3 f, long budget, float scale) {
  if (!uploaded) return 0;
  auto dist = [&](const Tile& t) {
    float dx = std::max({t.box.min.x - f.x, 0.0f, f.x - t.box.max.x}), dz = std::max({t.box.min.z - f.z, 0.0f, f.z - t.box.max.z});
    return std::sqrt(dx * dx + dz * dz);
  };
  std::vector<std::pair<float, Tile*>> want;
  for (auto& t : scenery.tiles) {
    float d = dist(t);
    if (t.mesh.vboId && d > kStreamOut * scale) {
      nearResident -= t.mesh.vertexCount;
      UnloadMesh(t.mesh);
      t.mesh = Mesh{};
    } else if (!t.mesh.vboId && t.nearSrc && d < kStreamIn * scale) {
      want.push_back({d, &t});
    }
  }
  std::sort(want.begin(), want.end(), [](auto& a, auto& b) { return a.first < b.first; });
  long sent = 0;
  nearPending = 0;
  for (auto& [d, t] : want) {
    long n = long(t->nearSrc->pos.size());
    if (budget > 0 && sent > 0 && sent + n > budget) {
      nearPending += n;
      continue;
    }
    t->mesh = t->nearSrc->upload();
    sent += n;
  }
  nearResident += sent;
  return sent;
}

void Stage::unload() {
  if (!queued_) return;
  queue_.clear();
  terrain->unload();
  scenery.unload();
  queued_ = uploaded = false;
  nearPending = -1;
  nearResident = 0;
  uploadFrames = 0;
  uploadVerts = 0;
  uploadWorstMs = 0;
}

std::unique_ptr<Stage> buildStage(Course course, int index, bool trim, float density, bool smooth) {
  auto t0 = std::chrono::steady_clock::now();
  auto st = std::make_unique<Stage>();
  st->index = index;
  st->course = std::move(course);
  st->road = buildRoad(st->course, 160, 160);
  st->terrain = std::make_unique<Terrain>(st->course, st->road, smooth);
  // A trail's obstacles: placed once the land says where the bridges and
  // villages are, built by the scenery on the trail as it lies, and only
  // then is the riding line lifted over them.
  addObstacles(st->course, planObstacles(st->course, st->road, st->terrain->form));
  st->scenery = buildScenery(st->course, st->road, *st->terrain, trim, density);
  liftRoad(st->road, st->course);
  st->buildMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
  return st;
}

std::future<std::unique_ptr<Stage>> buildStageAsync(Course course, int index, float density, bool smooth) {
  return std::async(std::launch::async, [c = std::move(course), index, density, smooth]() mutable {
    return buildStage(std::move(c), index, true, density, smooth);
  });
}

std::string colName(unsigned seed) {
  // Invented names, kept to plain ASCII (the HUD font has no accents).
  static const char* kFirst[] = {"Col des", "Col du", "Passo dello", "Col de la", "Colle del", "Col d'"};
  static const char* kSecond[][6] = {
      {"Marmottes", "Aigles", "Sapins", "Trois Lacs", "Vaches", "Chamois"},
      {"Loup", "Lac Vert", "Grand Pin", "Rocher Blanc", "Mont Doux", "Vent"},
      {"Stambecco", "Larice", "Scoiattolo", "Sole", "Falco", "Ghiaccio"},
      {"Croix", "Combe", "Bergerie", "Source", "Cascade", "Marmotte"},
      {"Lupo", "Cervo", "Aquila", "Pino", "Lago", "Vento"},
      {"Arpette", "Aiguille", "Alpage", "Ombre", "Ours", "Orage"},
  };
  unsigned a = seed % 6, b = (seed / 6) % 6;
  std::string first = kFirst[a];
  return first + (first.back() == '\'' ? "" : " ") + kSecond[a][b];
}

Journey::Journey(const WorkoutSpec& spec, bool classic_) : stream(spec), classic(classic_) {
  if (!classic) return;
  route = findRoute(spec.route.empty() ? kFirstRoute : spec.route);
  if (!route && !routes().empty()) route = &routes().front();
  if (route) elevation = route->stages.front().startElevation;
}

float Journey::finishAt() const {
  float at = 0;
  if (route)
    for (const Course& c : route->stages) at += c.plan.finish >= 0 ? c.plan.finish : c.length;
  return at;
}

Course Journey::nextCourse() {
  Course c;
  if (route && built < int(route->stages.size())) {
    c = route->stages[size_t(built)];
  } else {
    unsigned seed = stream.spec().seed + unsigned(built) * 1013u;
    Bike bike = Bike(stream.spec().bike);
    std::vector<Segment> segs = stream.nextStage(3000);
    if (bike == Bike::Mtb) segs = trailify(segs, seed);
    c = makeCourse("", segs, elevation, seed);
    c.biome = stageBiome(stream.spec().scenery, stream.spec().seed, built);
    c.name = c.isClimb() ? (c.biome == BiomeId::Alpine ? colName(seed) : climbName(c.biome, seed))
                         : std::string(modeName(stream.spec().mode)) + "  \xC2\xB7  " + biome(c.biome).name;
  }
  c.bike = Bike(stream.spec().bike);
  c.roadWidth = bikeWidth(c.bike);
  c.obstacleLevel = c.bike == Bike::Mtb ? std::clamp(stream.spec().obstacles, 0, 2) : 0;
  elevation = c.startElevation + c.heightAt(c.length);
  built++;
  return c;
}
