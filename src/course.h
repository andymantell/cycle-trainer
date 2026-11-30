// A course (one stage of a ride): a run of segments of fixed grade,
// either generated from a workout or loaded from courses/*.json.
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
Course loadCourse(const std::string& path);
