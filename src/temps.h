// Temperatures for the frame-time panel (F1): the graphics card's and the
// CPU package's, read from Linux hwmon (/sys/class/hwmon/hwmonN). The hwmonN
// numbers change between boots, so each device is found by its "name" file.
// Pure file reads, no window or GL.
#pragma once
#include <string>

struct Temps {
  float gpuC = -1;      // below 0 when not available (no sensor, or the card is powered down)
  std::string gpuName;  // the driver, e.g. "nouveau", "amdgpu"
  float cpuC = -1;      // the CPU package; below 0 when not available
};

// root: the hwmon class directory (a test passes a made-up tree).
// A graphics card that is runtime-suspended is left asleep: its sensor is not
// read (reading can fail with EINVAL, or wake the card on some drivers).
Temps readTemps(const std::string& root = "/sys/class/hwmon");

// "GPU 68°C (nouveau)   CPU 55°C", the parts that are known; "" when neither is.
std::string tempLine(const Temps& t);
