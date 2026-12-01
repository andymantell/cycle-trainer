#include "profile.h"

#include "camera.h"

#include <algorithm>
#include <cstdio>
#include <random>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

const Jersey kJerseys[] = {
    {"Sky blue", {31, 143, 214, 255}, {255, 210, 63, 255}},  {"Racing red", {214, 52, 46, 255}, {245, 245, 245, 255}},
    {"Forest", {46, 140, 84, 255}, {245, 220, 90, 255}},     {"Sunshine", {245, 196, 40, 255}, {40, 40, 46, 255}},
    {"Midnight", {38, 46, 80, 255}, {240, 110, 60, 255}},    {"Pink", {232, 92, 160, 255}, {40, 40, 46, 255}},
    {"Orange", {242, 128, 40, 255}, {255, 255, 255, 255}},   {"Purple", {120, 80, 190, 255}, {250, 210, 70, 255}},
};
const int kJerseyCount = int(sizeof(kJerseys) / sizeof(kJerseys[0]));

using nlohmann::json;

namespace {
json rideJson(const WorkoutSpec& w) {
  return {{"minutes", w.minutes},     {"reps", w.reps},
          {"work_min", w.workMin},    {"rest_min", w.restMin},
          {"effort_pct", w.effortPct}, {"effort_grade", w.effortGrade},
          {"under_pct", w.underPct},  {"set_reps", w.setReps},
          {"min_grade", w.minGrade},  {"max_grade", w.maxGrade},
          {"hill_grade", w.hillGrade}, {"warm_min", w.warmMin},
          {"cool_min", w.coolMin},    {"difficulty", w.difficulty},
          {"same_route", w.sameRoute}, {"seed", w.seed},
          {"bike", w.bike},           {"scenery", w.scenery},
          {"control", w.control},     {"resistance", w.resistance},
          {"intensity", w.intensity}, {"obstacles", w.obstacles},
          {"ramp_start", w.rampStart}, {"ramp_step", w.rampStep},
          {"route", w.route}};
}
void readRide(const json& j, WorkoutSpec& w) {
  w.minutes = j.value("minutes", w.minutes);
  w.reps = j.value("reps", w.reps);
  w.workMin = j.value("work_min", w.workMin);
  w.restMin = j.value("rest_min", w.restMin);
  w.effortPct = j.value("effort_pct", w.effortPct);
  w.effortGrade = j.value("effort_grade", w.effortGrade);
  w.underPct = j.value("under_pct", w.underPct);
  w.setReps = j.value("set_reps", w.setReps);
  w.minGrade = j.value("min_grade", w.minGrade);
  w.maxGrade = j.value("max_grade", w.maxGrade);
  w.hillGrade = j.value("hill_grade", w.hillGrade);
  w.warmMin = j.value("warm_min", w.warmMin);
  w.coolMin = j.value("cool_min", w.coolMin);
  w.difficulty = j.value("difficulty", w.difficulty);
  w.sameRoute = j.value("same_route", w.sameRoute);
  w.seed = j.value("seed", w.seed);
  w.bike = j.value("bike", w.bike);
  w.scenery = j.value("scenery", w.scenery);
  w.obstacles = std::clamp(j.value("obstacles", w.obstacles), 0, 2);
  w.control = std::clamp(j.value("control", w.control), 0, 2);
  w.resistance = std::clamp(j.value("resistance", w.resistance), 0, 100);
  w.intensity = std::clamp(j.value("intensity", w.intensity), kMinIntensity, kMaxIntensity);
  w.rampStart = std::clamp(j.value("ramp_start", w.rampStart), 50, 300);
  w.rampStep = std::clamp(j.value("ramp_step", w.rampStep), 5, 50);
  w.route = j.value("route", w.route);
}
}  // namespace

std::string Profiles::dir() const {
  const char* xdg = std::getenv("XDG_CONFIG_HOME");
  const char* home = std::getenv("HOME");
  std::string base = xdg && *xdg ? xdg : std::string(home ? home : ".") + "/.config";
  return base + "/cycle-trainer";
}

namespace {
// The profiles in a profiles.json; false if it can't be read as one.
bool readProfiles(const std::string& path, std::vector<Profile>& list, int& last, std::string& trainer) {
  std::ifstream in(path);
  if (!in) return false;
  try {
    json j;
    in >> j;
    if (!j.is_object()) return false;
    std::vector<Profile> out;
    for (auto& p : j.value("profiles", json::array())) {
      Profile pr;
      pr.id = p.value("id", "");
      pr.name = p.value("name", pr.name);
      pr.riderKg = p.value("rider_kg", pr.riderKg);
      pr.bikeKg = p.value("bike_kg", pr.bikeKg);
      pr.ftp = p.value("ftp", pr.ftp);
      pr.age = p.value("age", 0);
      pr.maxHr = std::clamp(p.value("max_hr", 0), 0, 240);
      pr.seenMaxHr = std::clamp(p.value("seen_max_hr", 0), 0, 240);
      pr.jersey = p.value("jersey", 0) % kJerseyCount;
      pr.gears = p.value("gears", false);
      // Profiles saved before the chase camera became the default
      // (no "camera_v") wrote "diorama" whether or not the rider chose it:
      // they move to the new default once.
      CamMode cm = kDefaultCam;
      if (p.value("camera_v", 0) >= 2) camFromKey(p.value("camera", std::string()), &cm);
      else if (p.value("camera", std::string()) != "diorama") camFromKey(p.value("camera", std::string()), &cm);
      pr.camera = int(cm);
      pr.weeklyGoal = std::clamp(p.value("weekly_goal", pr.weeklyGoal), 0, 14);
      pr.lastCard = p.value("last_card", 0);
      if (pr.lastCard < 0 || pr.lastCard >= kRideCards) pr.lastCard = 0;  // a card since taken away
      auto rides = p.value("rides", json::array());
      for (size_t i = 0; i < rides.size() && i < size_t(kRideCards); i++) readRide(rides[i], pr.rides[i]);
      if (p.contains("strava")) {
        auto& s = p["strava"];
        pr.strava.enabled = s.value("enabled", false);
        pr.strava.athlete = s.value("athlete", "");
        pr.strava.refreshToken = s.value("refresh_token", "");
        pr.strava.accessToken = s.value("access_token", "");
        pr.strava.expiresAt = s.value("expires_at", 0L);
      }
      out.push_back(pr);
    }
    last = j.value("last", 0);
    trainer = j.value("trainer", "");
    list = std::move(out);
    return true;
  } catch (const std::exception&) {
    return false;
  }
}
}  // namespace

void Profiles::load() {
  list.clear();
  problem.clear();
  const std::string path = dir() + "/profiles.json";
  std::error_code ec;
  if (std::filesystem::exists(path, ec) && !readProfiles(path, list, last, trainer)) {
    // Damaged (a write cut short, say): keep it to look at, and go back to
    // the copy from before the last save.
    list.clear();
    std::filesystem::rename(path, path + ".damaged", ec);
    if (readProfiles(path + ".bak", list, last, trainer)) {
      problem = "The profiles file was damaged: using the last good copy";
    } else {
      list.clear();
      problem = "The profiles file was damaged: it's kept as profiles.json.damaged";
    }
    std::printf("profiles: %s (%s)\n", problem.c_str(), path.c_str());
  }
  std::ifstream cin(dir() + "/config.json");
  if (cin) {
    try {
      json j;
      cin >> j;
      app.stravaClientId = j.value("strava_client_id", "");
      app.stravaClientSecret = j.value("strava_client_secret", "");
      app.browser = j.value("browser", "");
    } catch (const std::exception&) {
    }
  }
  if (list.empty()) list.push_back(Profile{});
  if (last < 0 || last >= int(list.size())) last = 0;
}

bool Profiles::save() {
  // Each profile gets a lasting id the first time it's saved.
  for (auto& p : list)
    while (p.id.empty() || std::count_if(list.begin(), list.end(), [&](const Profile& q) { return q.id == p.id; }) > 1) {
      static std::mt19937 rng(std::random_device{}());
      char b[17];
      std::snprintf(b, sizeof b, "%08x%08x", unsigned(rng()), unsigned(rng()));
      p.id = b;
    }
  std::error_code ec;
  std::filesystem::create_directories(dir(), ec);
  json j;
  j["last"] = last;
  if (!trainer.empty()) j["trainer"] = trainer;
  j["profiles"] = json::array();
  for (auto& p : list) {
    json rides = json::array();
    for (auto& w : p.rides) rides.push_back(rideJson(w));
    j["profiles"].push_back({{"id", p.id},
                             {"name", p.name},
                             {"last_card", p.lastCard},
                             {"rides", rides},
                             {"rider_kg", p.riderKg},
                             {"bike_kg", p.bikeKg},
                             {"ftp", p.ftp},
                             {"age", p.age},
                             {"max_hr", p.maxHr},
                             {"seen_max_hr", p.seenMaxHr},
                             {"jersey", p.jersey},
                             {"gears", p.gears},
                             {"camera", camKey(CamMode(std::clamp(p.camera, 0, kCamModes - 1)))},
                             {"camera_v", 2},
                             {"weekly_goal", p.weeklyGoal},
                             {"strava",
                              {{"enabled", p.strava.enabled},
                               {"athlete", p.strava.athlete},
                               {"refresh_token", p.strava.refreshToken},
                               {"access_token", p.strava.accessToken},
                               {"expires_at", p.strava.expiresAt}}}});
  }
  const std::string path = dir() + "/profiles.json", tmp = path + ".tmp", bak = path + ".bak";
  const auto ownerOnly = std::filesystem::perms::owner_read | std::filesystem::perms::owner_write;
  auto fail = [&](const std::string& why) {
    std::filesystem::remove(tmp, ec);
    problem = "Couldn't save the profiles (" + why + ")";
    std::printf("profiles: %s: %s\n", problem.c_str(), path.c_str());
    return false;
  };
  // Tokens are secrets: the file is this user's alone before anything is in it.
  { std::ofstream make(tmp, std::ios::trunc); }
  std::filesystem::permissions(tmp, ownerOnly, std::filesystem::perm_options::replace, ec);
  {
    std::ofstream out(tmp, std::ios::trunc);
    out << j.dump(2) << "\n";
    out.flush();
    if (!out) return fail("is the disk full?");
  }
  // The file as it was, in case this one turns out bad (see load).
  if (std::filesystem::exists(path, ec)) {
    std::filesystem::copy_file(path, bak, std::filesystem::copy_options::overwrite_existing, ec);
    std::filesystem::permissions(bak, ownerOnly, std::filesystem::perm_options::replace, ec);
  }
  std::filesystem::rename(tmp, path, ec);
  if (ec) return fail(ec.message());
  problem.clear();
  return true;
}
