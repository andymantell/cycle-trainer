// A course (one stage of a ride): a run of segments of fixed grade,
// either generated from a workout or loaded from courses/*.json.
// Distances in metres, grades in percent.
#pragma once
#include <string>
#include <vector>

// Where a stage is (see biome.h) and what it's ridden on.
// (New ones go on the end: a profile keeps its scenery choice as this number.)
enum class BiomeId { Alpine, Autumn, Canyon, Winter, Coast, Tuscany, Moor, Dunes };
enum class Bike { Road, Mtb };
// Rolling resistance, drag area and track width for each bike: a road bike
// on tarmac; a mountain bike, upright, on knobbly tyres on a dirt trail.
inline float bikeCrr(Bike b) { return b == Bike::Mtb ? 0.011f : 0.005f; }
inline float bikeCda(Bike b) { return b == Bike::Mtb ? 0.42f : 0.32f; }
inline float bikeWidth(Bike b) { return b == Bike::Mtb ? 2.2f : 6.0f; }

struct Segment {
  float length = 0;
  float grade = 0;
  std::string label;  // shown on the HUD, e.g. "Effort 2 of 5", "Recover"
  bool effort = false;  // a work interval
  float target = 0;     // power to ride at, % of FTP; 0 none given, -1 flat out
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
