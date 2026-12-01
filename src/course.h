// A course (one stage of a ride): a run of segments of fixed grade,
// either generated from a workout or a stage of a named route (route.h).
// Distances in metres, grades in percent.
#pragma once
#include <string>
#include <vector>

// Where a stage is (see biome.h) and what it's ridden on.
// (New ones go on the end: a profile keeps its scenery choice as this number.)
enum class BiomeId { Alpine, Autumn, Canyon, Winter, Coast, Tuscany, Moor, Dunes, Volcano, Rainforest, Savanna, Fjord, Provence, Sakura, Neon };
enum class Bike { Road, Mtb };
// Rolling resistance, drag area and track width for each bike: a road bike
// on tarmac; a mountain bike, upright, on knobbly tyres on singletrack, a
// line of dirt worn about a foot wide through the grass and the woods.
inline float bikeCrr(Bike b) { return b == Bike::Mtb ? 0.011f : 0.005f; }
inline float bikeCda(Bike b) { return b == Bike::Mtb ? 0.42f : 0.32f; }
inline float bikeWidth(Bike b) { return b == Bike::Mtb ? 0.3f : 6.0f; }

struct Segment {
  float length = 0;
  float grade = 0;
  std::string label;  // shown on the HUD, e.g. "Effort 2 of 5", "Recover"
  bool effort = false;  // a work interval
  float target = 0;     // power to ride at, % of FTP; 0 none given, -1 flat out
};

// Something on a mountain bike trail to ride up and over (see obstacle.h):
// the rider is lifted over it, and the trail rides steeper by `bump` for a
// few seconds as they reach it.
enum class ObstacleKind { Roots, Logs, RockRoll, Ladder, Rollers };
struct Obstacle {
  ObstacleKind kind = ObstacleKind::Logs;
  float at = 0;      // where it starts, a whole metre of course distance
  float length = 0;  // metres of trail it covers
  float bump = 0;    // the extra grade at its height, percent
};

// What a stretch of road passes through (see landform.h).
enum class Setting { Open, Balcony, Gorge, Ridge, Woods, Village };
constexpr int kSettings = 6;

struct Stretch {
  Setting kind = Setting::Open;
  float from = 0, to = 0;  // course distance
  int side = 1;            // balcony: the uphill side; gorge: the taller wall (+1 right, -1 left)
  float size = 1;          // how big its landform is, about 0.7 to 1.3
};

// A hand-laid stage of a named route (route.h): instead of leaving the land
// and what stands on it to the seed, the route says which stretches the
// road passes through, where the streams cross, which landmarks stand
// where, and what each place is called.
//
// One thing standing by the road (a church, a lighthouse, a ruin) on its
// own levelled ground, clear of the trees.
struct Landmark {
  std::string model;
  float at = 0;      // course distance
  int side = 1;      // +1 right of the road, -1 left
  float off = 20;    // metres from the road's edge to its middle
  float raise = 0;   // its ground above the road (a knoll for a castle), metres
  float pad = 10;    // radius of the ground levelled for it
  float scale = 1;
  float turn = 0;    // degrees, on top of facing the road
  bool over = false;  // astride the road, like a gantry (an arch, a gate): side and off don't count
};
// A run of things along the road: an avenue of cypresses, lanterns up a
// trail, a crowd at the finish, stalls in a market square.
struct PropRow {
  std::vector<std::string> models;  // taken in turn
  float from = 0, to = 0, every = 10;
  int side = 0;                    // +1, -1, or 0 for both
  float off = 3, jitter = 0;       // metres from the road's edge; and how far each strays, along and across
  float scale = 1, vary = 0;       // size, and how much it varies (0.2: 0.8 to 1.2)
  enum Face { Road, Along, Away, Any } face = Road;
  bool over = false;               // astride the road (gates over a trail)
  float turn = 0;                  // degrees, on top of the way it faces
  bool plant = false;              // sways in the wind
};
// A piece of geology by the road: a knoll, a crag standing out of the land,
// a butte with a flat top, a hollow, or a lake (a hollow taken down below
// the stage's water line, so only by a low stretch of road).
struct Mound {
  enum Kind { Knoll, Crag, Butte, Hollow, Lake } kind = Knoll;
  float at = 0;
  int side = 1;
  float off = 60;      // metres from the road to its middle
  float radius = 40, height = 20;
};
// Somewhere with a name: said on the HUD as the rider reaches it.
struct Place {
  float at = 0;
  std::string name, note;
};
struct PlannedBridge {
  float at = 0;
  float depth = 0;  // 0: the usual
};
struct PlannedObstacle {
  ObstacleKind kind = ObstacleKind::Logs;
  float at = 0;
};
struct Curation {
  bool on = false;
  std::vector<Stretch> stretches;
  std::vector<PlannedBridge> bridges;
  float open = -1, openDir = 0, relief = -1;  // the stage as a whole (landform.h); below 0: from the seed
  std::vector<Landmark> landmarks;
  std::vector<PropRow> rows;
  std::vector<Mound> mounds;
  std::vector<Place> places;
  std::vector<PlannedObstacle> obstacles;  // a trail's; none given: placed from the seed as usual
  bool start = false;    // the route starts on this stage: a banner over the road
  float finish = -1;     // the route's finish line, course distance; below 0: not on this stage
};

struct Course {
  std::string name;
  unsigned seed = 1;
  float startElevation = 0;  // metres above sea level at the start
  float length = 0;          // total distance
  float roadWidth = 6;
  BiomeId biome = BiomeId::Alpine;
  Bike bike = Bike::Road;
  std::vector<Segment> segments;
  // Mountain bike trails: 0 none, 1 gentle, 2 full (obstacle.h); and the
  // ones the stage was built with, in order along the trail.
  int obstacleLevel = 0;
  std::vector<Obstacle> obstacles;
  Curation plan;  // a named route's stage: what it lays where

  // Sampled every metre: height above the start, and the grade (percent)
  // with segment changes eased over a few tens of metres.
  std::vector<float> height, grade;

  float heightAt(float s) const;  // metres above the start
  float gradeAt(float s) const;   // percent
  const Segment* segmentAt(float s, float* into = nullptr, float* left = nullptr) const;
  float gain() const;             // total metres climbed
  float top() const;              // highest point above the start
  float summitAt() const;         // distance of the highest point
  bool isClimb() const;           // one big climb to a summit worth an arch
};

Course makeCourse(std::string name, std::vector<Segment> segs, float startElevation, unsigned seed);
