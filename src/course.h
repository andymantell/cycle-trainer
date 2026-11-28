// A course: what the rider climbs, as a list of segments of fixed grade,
// loaded from courses/*.json. Distances in metres, grades in percent.
#pragma once
#include <string>
#include <vector>

struct SetPiece {
  std::string kind;  // "chalet", "cows", "marmots"
  float at = 0;      // distance along the course
  int side = 1;      // +1 uphill side of the road, -1 downhill side
};

struct Course {
  std::string name, type, biome;
  unsigned seed = 1;
  float startElevation = 0;  // metres above sea level at the start
  float length = 0;          // total distance
  float roadWidth = 6, legLength = 300, legSpacing = 44;
  std::vector<SetPiece> setPieces;

  // Sampled every metre: height above the start, and the grade (percent)
  // with segment changes eased over a few tens of metres.
  std::vector<float> height, grade;

  float heightAt(float s) const;  // metres above the start
  float gradeAt(float s) const;   // percent
  float gain() const { return height.empty() ? 0 : height.back(); }
};

Course loadCourse(const std::string& path);
