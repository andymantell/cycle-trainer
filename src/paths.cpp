#include "paths.h"

#include <filesystem>
#include <system_error>

#ifndef TRAINER_VERSION
#define TRAINER_VERSION "dev"
#endif

namespace fs = std::filesystem;

std::string exePath() {
  std::error_code ec;
  fs::path p = fs::read_symlink("/proc/self/exe", ec);
  return ec ? std::string() : p.string();
}

std::string dataRoot() {
  static const std::string root = [] {
    std::string exe = exePath();
    if (!exe.empty()) {
      fs::path dir = fs::path(exe).parent_path();
      std::error_code ec;
      if (fs::is_directory(dir / "shaders", ec) && fs::is_directory(dir / "assets", ec)) return dir.string();
    }
    return std::string(TRAINER_ROOT);
  }();
  return root;
}

const char* trainerVersion() { return TRAINER_VERSION; }
