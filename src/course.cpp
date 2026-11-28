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

Course loadCourse(const std::string& path) {
  std::ifstream in(path);
  if (!in) throw std::runtime_error("cannot open course " + path);
  nlohmann::json j;
  in >> j;

  Course c;
  c.name = j.value("name", "Unnamed");
  c.type = j.value("type", "road");
  c.biome = j.value("biome", "alpine");
  c.seed = j.value("seed", 1u);
  c.startElevation = j.value("start_elevation", 0.0f);
  if (j.contains("road")) {
    auto& r = j["road"];
    c.roadWidth = r.value("width", c.roadWidth);
    c.legLength = r.value("leg_length", c.legLength);
    c.legSpacing = r.value("leg_spacing", c.legSpacing);
  }
  for (auto& p : j.value("set_pieces", nlohmann::json::array()))
    c.setPieces.push_back({p.value("kind", ""), p.value("at", 0.0f), p.value("side", 1)});

  // Raw grade per metre, straight from the segments.
  std::vector<float> raw;
  for (auto& seg : j.at("segments")) {
    int n = int(std::lround(seg.at("length").get<float>()));
    float g = seg.at("grade").get<float>();
    for (int i = 0; i < n; i++) raw.push_back(g);
  }
  if (raw.empty()) throw std::runtime_error("course has no segments: " + path);
  c.length = float(raw.size());

  // Ease the changes of grade: a 40 m moving average, so the trainer's
  // resistance and the road both ramp rather than step.
  const int half = 20;
  c.grade.resize(raw.size() + 1);
  for (size_t i = 0; i <= raw.size(); i++) {
    float sum = 0;
    int n = 0;
    for (int k = -half; k <= half; k++) {
      long idx = std::clamp<long>(long(i) + k, 0, long(raw.size()) - 1);
      sum += raw[size_t(idx)];
      n++;
    }
    c.grade[i] = sum / float(n);
  }
  c.height.resize(c.grade.size());
  c.height[0] = 0;
  for (size_t i = 1; i < c.grade.size(); i++) c.height[i] = c.height[i - 1] + c.grade[i - 1] / 100.0f;
  return c;
}
