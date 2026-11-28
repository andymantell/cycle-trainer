#include "course.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>

static float sampleAt(const std::vector<float>& v, float s) {
  if (v.empty()) return 0;
  s = std::clamp(s, 0.0f, float(v.size() - 1));
  size_t i = size_t(s);
  if (i + 1 >= v.size()) return v.back();
  float f = s - float(i);
  return v[i] * (1 - f) + v[i + 1] * f;
}

float Course::heightAt(float s) const { return sampleAt(height, s); }
float Course::gradeAt(float s) const { return sampleAt(grade, s); }

const Segment* Course::segmentAt(float s, float* into, float* left) const {
  float a = 0;
  for (auto& seg : segments) {
    if (s < a + seg.length || &seg == &segments.back()) {
      if (into) *into = s - a;
      if (left) *left = a + seg.length - s;
      return &seg;
    }
    a += seg.length;
  }
  return nullptr;
}

float Course::gain() const {
  float g = 0;
  for (size_t i = 1; i < height.size(); i++) g += std::max(0.0f, height[i] - height[i - 1]);
  return g;
}

float Course::top() const { return height.empty() ? 0 : *std::max_element(height.begin(), height.end()); }

float Course::summitAt() const {
  return height.empty() ? 0 : float(std::max_element(height.begin(), height.end()) - height.begin());
}

bool Course::isClimb() const {
  // A summit worth marking: at least 120 m above the lowest point before it.
  float s = summitAt();
  if (s > length - 150) return false;  // the road must go over the top here
  float low = *std::min_element(height.begin(), height.begin() + long(s) + 1);
  return top() - low > 120;
}

Course makeCourse(std::string name, std::vector<Segment> segs, float startElevation, unsigned seed) {
  Course c;
  c.name = std::move(name);
  c.seed = seed;
  c.startElevation = startElevation;
  c.segments = std::move(segs);
  std::vector<float> raw;
  for (auto& seg : c.segments) {
    int n = std::max(1, int(std::lround(seg.length)));
    for (int i = 0; i < n; i++) raw.push_back(seg.grade);
  }
  if (raw.empty()) throw std::runtime_error("course has no segments");
  c.length = float(raw.size());

  // Ease the changes of grade with a 40 m moving average, so the trainer's
  // resistance and the road both ramp rather than step.
  const long half = 20, n = long(raw.size());
  std::vector<float> prefix(raw.size() + 1, 0);
  for (size_t i = 0; i < raw.size(); i++) prefix[i + 1] = prefix[i] + raw[i];
  c.grade.resize(raw.size() + 1);
  for (long i = 0; i <= n; i++) {
    long a = std::max(0L, i - half), b = std::min(n, i + half + 1);
    float sum = prefix[size_t(b)] - prefix[size_t(a)];
    // Pad the ends with the end grades.
    sum += float(std::max(0L, half - i)) * raw.front() + float(std::max(0L, i + half + 1 - n)) * raw.back();
    c.grade[size_t(i)] = sum / float(2 * half + 1);
  }
  c.height.resize(c.grade.size());
  c.height[0] = 0;
  for (size_t i = 1; i < c.grade.size(); i++) c.height[i] = c.height[i - 1] + c.grade[i - 1] / 100.0f;
  return c;
}

Course loadCourse(const std::string& path) {
  std::ifstream in(path);
  if (!in) throw std::runtime_error("cannot open course " + path);
  nlohmann::json j;
  in >> j;
  std::vector<Segment> segs;
  for (auto& s : j.at("segments")) segs.push_back({s.at("length").get<float>(), s.at("grade").get<float>(), "", false});
  Course c = makeCourse(j.value("name", "Unnamed"), segs, j.value("start_elevation", 0.0f), j.value("seed", 1u));
  if (j.contains("road")) c.roadWidth = j["road"].value("width", c.roadWidth);
  return c;
}
