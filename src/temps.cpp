#include "temps.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <vector>

namespace fs = std::filesystem;

static std::string firstLine(const fs::path& p) {
  std::ifstream f(p);
  std::string s;
  if (f) std::getline(f, s);
  return s;
}

// A tempN_input in millidegrees, as °C; below 0 when it can't be read.
static float readMilli(const fs::path& p) {
  std::ifstream f(p);
  long v = 0;
  if (!(f >> v)) return -1;
  return float(v) / 1000.0f;
}

// Graphics drivers with a hwmon temperature, best first if there are two.
static int gpuRank(const std::string& name) {
  static const char* kNames[] = {"nouveau", "amdgpu", "radeon", "nvidia", "i915", "xe"};
  for (int i = 0; i < int(sizeof kNames / sizeof *kNames); i++)
    if (name == kNames[i]) return i;
  return -1;
}

static bool isCpu(const std::string& name) { return name == "coretemp" || name == "k10temp" || name == "zenpower"; }

// The CPU package sensor: the tempN whose label names the package (coretemp's
// "Package id 0", k10temp's "Tctl"), else temp1.
static float cpuPackage(const fs::path& dir) {
  std::error_code ec;
  for (const auto& e : fs::directory_iterator(dir, ec)) {
    std::string f = e.path().filename().string();
    if (f.rfind("temp", 0) != 0 || f.size() < 7 || f.compare(f.size() - 6, 6, "_label") != 0) continue;
    std::string label = firstLine(e.path());
    if (label.rfind("Package", 0) == 0 || label == "Tctl" || label == "Tdie") {
      float c = readMilli(dir / (f.substr(0, f.size() - 6) + "_input"));
      if (c >= 0) return c;
    }
  }
  return readMilli(dir / "temp1_input");
}

// Whether the device behind a hwmon entry is powered: runtime_status absent
// (no runtime power management) or "active".
static bool awake(const fs::path& dir) {
  std::string s = firstLine(dir / "device" / "power" / "runtime_status");
  return s.empty() || s == "active";
}

Temps readTemps(const std::string& root) {
  Temps t;
  int bestGpu = 1 << 30;
  std::error_code ec;
  std::vector<fs::path> dirs;
  for (const auto& e : fs::directory_iterator(root, ec)) dirs.push_back(e.path());
  for (const fs::path& dir : dirs) {
    std::string name = firstLine(dir / "name");
    if (isCpu(name)) {
      if (t.cpuC < 0) t.cpuC = cpuPackage(dir);
      continue;
    }
    int rank = gpuRank(name);
    if (rank < 0 || rank >= bestGpu || !awake(dir)) continue;
    float c = readMilli(dir / "temp1_input");
    if (c < 0) continue;
    t.gpuC = c, t.gpuName = name, bestGpu = rank;
  }
  return t;
}

std::string tempLine(const Temps& t) {
  char buf[96];
  std::string out;
  if (t.gpuC >= 0) {
    std::snprintf(buf, sizeof buf, "GPU %.0f°C (%s)", double(t.gpuC), t.gpuName.c_str());
    out = buf;
  }
  if (t.cpuC >= 0) {
    std::snprintf(buf, sizeof buf, "CPU %.0f°C", double(t.cpuC));
    out += (out.empty() ? "" : "   ") + std::string(buf);
  }
  return out;
}
