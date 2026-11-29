#include "graphics.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

using nlohmann::json;

GraphicsPreset presetFor(Quality q) {
  GraphicsPreset p;  // Medium
  if (q == Quality::Low) {
    // Fewer pixels to fill (the HD 4000's weak point), a coarser shadow
    // map, full detail and shadows pulled in, a little more haze so the
    // shorter scenery reach doesn't show, and a third fewer trees.
    p.shadowMap = 1024;
    p.renderScale = 0.75f;
    p.lodScale = 0.7f;
    p.roadSceneryReach = 1800;
    p.roadFogEnd = 2400;
    p.farShadowDistance = 800;
    p.treeDensity = 0.65f;
  } else if (q == Quality::High) {
    // A sharper shadow map, full detail further out (and kept on the GPU
    // further round the rider to match), scenery and shadows to the haze,
    // and thicker woods.
    p.shadowMap = 4096;
    p.lodScale = 1.4f;
    p.streamScale = 1.4f;
    p.roadSceneryReach = 3200;
    p.farShadowDistance = 2600;
    p.treeDensity = 1.2f;
  }
  return p;
}

const char* qualityName(Quality q) {
  switch (q) {
    case Quality::Low: return "Low";
    case Quality::High: return "High";
    default: return "Medium";
  }
}

bool parseQuality(const std::string& s, Quality& out) {
  std::string l = s;
  std::transform(l.begin(), l.end(), l.begin(), [](unsigned char c) { return char(std::tolower(c)); });
  for (int i = 0; i < kQualityCount; i++) {
    std::string n = qualityName(Quality(i));
    std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    if (l == n) return out = Quality(i), true;
  }
  return false;
}

Quality loadGraphicsSettings(const std::string& dir) {
  std::ifstream in(dir + "/graphics.json");
  if (!in) return Quality::Medium;
  json j;
  try {
    in >> j;
  } catch (const std::exception&) {
    return Quality::Medium;
  }
  Quality q = Quality::Medium;
  if (j.is_object() && j.contains("quality") && j["quality"].is_string()) parseQuality(j["quality"].get<std::string>(), q);
  return q;
}

bool saveGraphicsSettings(const std::string& dir, Quality q) {
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  std::string name = qualityName(q);
  std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return char(std::tolower(c)); });
  json j = {{"quality", name}};
  std::string path = dir + "/graphics.json", tmp = path + ".tmp";
  {
    std::ofstream out(tmp);
    if (!out) return false;
    out << j.dump(2) << "\n";
    if (!out) return false;
  }
  std::filesystem::rename(tmp, path, ec);
  return !ec;
}
