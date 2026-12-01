// The F1 panel's temperatures, read from a made-up /sys/class/hwmon: devices
// found by name (hwmonN changes between boots), a suspended card left alone,
// and the line hidden when nothing is known.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

#include <unistd.h>

#include "temps.h"

namespace fs = std::filesystem;

static int failures = 0;
#define CHECK(c)                                                           \
  do {                                                                     \
    if (!(c)) std::printf("FAIL line %d: %s\n", __LINE__, #c), failures++; \
  } while (0)

static void put(const fs::path& p, const std::string& s) {
  fs::create_directories(p.parent_path());
  std::ofstream(p) << s << "\n";
}

int main() {
  fs::path root = fs::temp_directory_path() / ("temps_test_" + std::to_string(::getpid()));
  fs::remove_all(root);

  // Nothing there: no line.
  {
    Temps t = readTemps((root / "missing").string());
    CHECK(t.gpuC < 0 && t.cpuC < 0);
    CHECK(tempLine(t).empty());
  }

  // The Dell: coretemp with a package sensor and per-core ones, nouveau
  // powered, and something else (the battery) that isn't either.
  fs::path a = root / "dell";
  put(a / "hwmon0/name", "BAT0");
  put(a / "hwmon0/temp1_input", "30000");
  put(a / "hwmon3/name", "coretemp");
  put(a / "hwmon3/temp2_label", "Core 0");
  put(a / "hwmon3/temp2_input", "61000");
  put(a / "hwmon3/temp1_label", "Package id 0");
  put(a / "hwmon3/temp1_input", "64000");
  put(a / "hwmon5/name", "nouveau");
  put(a / "hwmon5/temp1_input", "68500");
  put(a / "hwmon5/device/power/runtime_status", "active");
  {
    Temps t = readTemps(a.string());
    CHECK(t.cpuC == 64);
    CHECK(t.gpuC == 68.5f);
    CHECK(t.gpuName == "nouveau");
    CHECK(tempLine(t) == "GPU 68°C (nouveau)   CPU 64°C" || tempLine(t) == "GPU 69°C (nouveau)   CPU 64°C");
  }

  // The card runtime-suspended: not read (its file may still hold a number),
  // only the CPU shows.
  put(a / "hwmon5/device/power/runtime_status", "suspended");
  {
    Temps t = readTemps(a.string());
    CHECK(t.gpuC < 0);
    CHECK(tempLine(t) == "CPU 64°C");
  }

  // Powered but the read fails (an empty or unreadable file): hidden.
  put(a / "hwmon5/device/power/runtime_status", "active");
  put(a / "hwmon5/temp1_input", "");
  CHECK(readTemps(a.string()).gpuC < 0);

  // AMD: k10temp's Tctl; amdgpu with no runtime PM file counts as awake.
  fs::path b = root / "amd";
  put(b / "hwmon1/name", "k10temp");
  put(b / "hwmon1/temp1_label", "Tctl");
  put(b / "hwmon1/temp1_input", "55250");
  put(b / "hwmon2/name", "amdgpu");
  put(b / "hwmon2/temp1_input", "47000");
  {
    Temps t = readTemps(b.string());
    CHECK(t.cpuC == 55.25f);
    CHECK(t.gpuC == 47 && t.gpuName == "amdgpu");
    CHECK(tempLine(t) == "GPU 47°C (amdgpu)   CPU 55°C");
  }

  // A CPU sensor with no labels: temp1. GPU only: no CPU part.
  fs::path c = root / "plain";
  put(c / "hwmon0/name", "coretemp");
  put(c / "hwmon0/temp1_input", "50000");
  CHECK(readTemps(c.string()).cpuC == 50);
  fs::path d = root / "gpuonly";
  put(d / "hwmon0/name", "radeon");
  put(d / "hwmon0/temp1_input", "70000");
  CHECK(tempLine(readTemps(d.string())) == "GPU 70°C (radeon)");

  fs::remove_all(root);
  if (failures == 0) std::printf("temps: all passed\n");
  return failures == 0 ? 0 : 1;
}
