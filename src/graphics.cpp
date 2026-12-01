#include "graphics.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

using nlohmann::json;

GraphicsPreset presetFor(Quality q) {
  GraphicsPreset p;  // Medium
  // Light antialiasing: 2x multisampling smooths the edges that shimmer as
  // the camera moves (FXAA alone smooths them in a still picture only).
  p.msaa = 2;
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
    p.msaa = 0;  // FXAA only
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
    p.msaa = 4;
  }
  return p;
}

int msaaSamples(int wanted, int maxSamples) {
  if (wanted < 2 || maxSamples < 2) return 0;
  return std::min(wanted, maxSamples);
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

GraphicsSettings loadGraphicsSettings(const std::string& dir) {
  GraphicsSettings g;
  std::ifstream in(dir + "/graphics.json");
  if (!in) return g;
  json j;
  try {
    in >> j;
  } catch (const std::exception&) {
    return g;
  }
  if (!j.is_object()) return g;
  if (j.contains("quality") && j["quality"].is_string()) parseQuality(j["quality"].get<std::string>(), g.quality);
  if (j.contains("shading") && j["shading"].is_string()) g.smooth = j["shading"].get<std::string>() == "smooth";
  return g;
}

bool saveGraphicsSettings(const std::string& dir, const GraphicsSettings& g) {
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  std::string name = qualityName(g.quality);
  std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return char(std::tolower(c)); });
  json j = {{"quality", name}, {"shading", g.smooth ? "smooth" : "flat"}};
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

std::vector<GraphicsRow> graphicsRows(bool midRide) {
  if (midRide) return {GraphicsRow::Quality, GraphicsRow::Shading, GraphicsRow::Done};
  return {GraphicsRow::Quality, GraphicsRow::Shading, GraphicsRow::Benchmark, GraphicsRow::Done};
}

const char* graphicsNote(bool midRide) {
  // Mid-ride the next stage is already built (or building), so the trees
  // and the land's shading change from the one after it.
  return midRide ? "The picture changes as you choose; the trees and the hills from the stage after next"
                 : "The picture behind changes as you choose; the trees and the hills from the next ride";
}
