#include "sound_settings.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

using nlohmann::json;

sfx::Mix loadSoundSettings(const std::string& dir) {
  sfx::Mix m;
  std::ifstream in(dir + "/sound.json");
  if (!in) return m;
  json j;
  try {
    in >> j;
  } catch (const std::exception&) {
    return m;
  }
  if (!j.is_object()) return m;
  auto level = [&](const char* key, float& v) {
    if (j.contains(key) && j[key].is_number()) v = std::clamp(j[key].get<float>(), 0.0f, 1.0f);
  };
  level("master", m.master);
  level("ambient", m.ambient);
  level("bike", m.bike);
  level("game", m.game);
  if (j.contains("muted") && j["muted"].is_boolean()) m.muted = j["muted"].get<bool>();
  return m;
}

bool saveSoundSettings(const std::string& dir, const sfx::Mix& m) {
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  json j = {{"master", m.master}, {"ambient", m.ambient}, {"bike", m.bike}, {"game", m.game}, {"muted", m.muted}};
  std::string path = dir + "/sound.json", tmp = path + ".tmp";
  {
    std::ofstream out(tmp);
    if (!out) return false;
    out << j.dump(2) << "\n";
    if (!out) return false;
  }
  std::filesystem::rename(tmp, path, ec);
  return !ec;
}
