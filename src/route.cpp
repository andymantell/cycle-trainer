#include "route.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>

#include "biome.h"
#include "landform.h"
#include "paths.h"

using nlohmann::json;

namespace {

int sideOf(const json& j, int fallback) {
  if (!j.contains("side")) return fallback;
  const json& s = j["side"];
  if (s.is_string()) {
    std::string v = s.get<std::string>();
    if (v == "left") return -1;
    if (v == "right") return 1;
    if (v == "both") return 0;
    throw std::runtime_error("side \"" + v + "\" (left, right or both)");
  }
  int v = s.get<int>();
  return v < 0 ? -1 : v > 0 ? 1 : 0;
}

ObstacleKind obstacleOf(const std::string& k) {
  static const char* kNames[] = {"roots", "logs", "rock", "ramp", "rollers"};
  for (int i = 0; i < 5; i++)
    if (k == kNames[i]) return ObstacleKind(i);
  throw std::runtime_error("obstacle \"" + k + "\" (roots, logs, rock, ramp or rollers)");
}

Course stageFrom(const json& j, const Route& r, int index, int count, float startElevation) {
  std::vector<Segment> segs;
  for (auto& s : j.at("segments")) segs.push_back({s.at("length").get<float>(), s.at("grade").get<float>(), "", false});
  const unsigned seed = j.value("seed", 1u);
  if (r.bike == Bike::Mtb) segs = trailify(segs, seed);
  Course c = makeCourse(j.value("name", r.name), segs, startElevation, seed);
  c.bike = r.bike;
  c.roadWidth = bikeWidth(r.bike);
  std::string biomeKey = j.value("biome", "alpine");
  if (!biomeFromKey(biomeKey, &c.biome)) throw std::runtime_error("biome \"" + biomeKey + "\"");

  Curation& p = c.plan;
  p.on = true;
  auto within = [&](float at, const char* what) {
    if (at < 0 || at > c.length) throw std::runtime_error(std::string(what) + " at " + std::to_string(int(at)) + " m is off the stage");
    return at;
  };
  if (j.contains("land")) {
    const json& l = j["land"];
    p.open = l.value("open", -1.0f);
    p.openDir = l.value("open_dir", 0.0f) * 0.0174533f;
    p.relief = l.value("relief", -1.0f);
  }
  for (auto& s : j.value("stretches", json::array())) {
    Stretch st;
    std::string kind = s.at("kind").get<std::string>();
    if (!settingFromName(kind, &st.kind) || st.kind == Setting::Open) throw std::runtime_error("stretch kind \"" + kind + "\"");
    st.from = within(s.at("from").get<float>(), "a stretch"), st.to = within(s.at("to").get<float>(), "a stretch");
    if (st.to - st.from < 80) throw std::runtime_error("a " + kind + " stretch shorter than 80 m");
    if (!p.stretches.empty() && st.from < p.stretches.back().to) throw std::runtime_error("stretches overlap or are out of order at " + std::to_string(int(st.from)) + " m");
    st.side = sideOf(s, 1) < 0 ? -1 : 1;
    st.size = std::clamp(s.value("size", 1.0f), 0.4f, 1.8f);
    p.stretches.push_back(st);
    if (s.contains("name")) p.places.push_back({st.from + 30, s["name"].get<std::string>(), s.value("note", "")});
  }
  for (auto& b : j.value("bridges", json::array())) p.bridges.push_back({within(b.at("at").get<float>(), "a bridge"), b.value("depth", 0.0f)});
  for (auto& l : j.value("landmarks", json::array())) {
    Landmark lm;
    lm.model = l.at("model").get<std::string>();
    lm.at = within(l.at("at").get<float>(), "a landmark");
    lm.side = sideOf(l, 1) < 0 ? -1 : 1;
    lm.off = l.value("off", lm.off), lm.raise = l.value("raise", 0.0f), lm.pad = l.value("pad", lm.pad);
    lm.scale = l.value("scale", 1.0f), lm.turn = l.value("turn", 0.0f), lm.over = l.value("over", false);
    p.landmarks.push_back(lm);
    if (l.contains("name")) p.places.push_back({std::max(0.0f, lm.at - 40), l["name"].get<std::string>(), l.value("note", "")});
  }
  for (auto& rj : j.value("rows", json::array())) {
    PropRow row;
    if (rj.at("models").is_string()) row.models.push_back(rj["models"].get<std::string>());
    else row.models = rj["models"].get<std::vector<std::string>>();
    row.from = within(rj.at("from").get<float>(), "a row"), row.to = within(rj.at("to").get<float>(), "a row");
    row.every = std::max(0.5f, rj.value("every", row.every));
    row.side = sideOf(rj, 0);
    row.off = rj.value("off", row.off), row.jitter = rj.value("jitter", 0.0f);
    row.scale = rj.value("scale", 1.0f), row.vary = rj.value("vary", 0.0f);
    std::string face = rj.value("face", "road");
    row.face = face == "along" ? PropRow::Along : face == "away" ? PropRow::Away : face == "any" ? PropRow::Any : PropRow::Road;
    row.over = rj.value("over", false), row.plant = rj.value("plant", false);
    row.turn = rj.value("turn", 0.0f);
    p.rows.push_back(row);
  }
  for (auto& mj : j.value("mounds", json::array())) {
    Mound m;
    std::string kind = mj.value("kind", "knoll");
    static const char* kKinds[] = {"knoll", "crag", "butte", "hollow", "lake"};
    int k = 0;
    while (k < 5 && kind != kKinds[k]) k++;
    if (k == 5) throw std::runtime_error("mound kind \"" + kind + "\"");
    m.kind = Mound::Kind(k);
    m.at = within(mj.at("at").get<float>(), "a mound");
    m.side = sideOf(mj, 1) < 0 ? -1 : 1;
    m.off = mj.value("off", m.off), m.radius = mj.value("radius", m.radius), m.height = mj.value("height", m.height);
    p.mounds.push_back(m);
  }
  for (auto& pj : j.value("places", json::array()))
    p.places.push_back({within(pj.at("at").get<float>(), "a place"), pj.at("name").get<std::string>(), pj.value("note", "")});
  std::stable_sort(p.places.begin(), p.places.end(), [](const Place& a, const Place& b) { return a.at < b.at; });
  for (auto& oj : j.value("obstacles", json::array()))
    p.obstacles.push_back({obstacleOf(oj.at("kind").get<std::string>()), within(oj.at("at").get<float>(), "an obstacle")});
  p.start = index == 0;
  if (index == count - 1) p.finish = std::clamp(j.value("finish_at", c.length - 40), 100.0f, c.length - 2);
  return c;
}

}  // namespace

float Route::length() const {
  float l = 0;
  for (auto& c : stages) l += c.plan.finish >= 0 ? c.plan.finish : c.length;
  return l;
}

float Route::gain() const {
  float g = 0;
  for (auto& c : stages) {
    size_t n = c.plan.finish >= 0 ? std::min(c.height.size(), size_t(c.plan.finish) + 1) : c.height.size();
    for (size_t i = 1; i < n; i++) g += std::max(0.0f, c.height[i] - c.height[i - 1]);
  }
  return g;
}

std::vector<float> Route::sketch(int n) const {
  std::vector<float> all;
  float base = 0;
  for (auto& c : stages) {
    float end = c.plan.finish >= 0 ? c.plan.finish : c.length;
    for (float s = 0; s < end; s += 20) all.push_back(base + c.heightAt(s));
    base += c.heightAt(end);
  }
  std::vector<float> out(size_t(std::max(n, 2)), 0);
  if (all.empty()) return out;
  float lo = *std::min_element(all.begin(), all.end()), hi = *std::max_element(all.begin(), all.end());
  for (size_t i = 0; i < out.size(); i++) {
    float v = all[std::min(all.size() - 1, size_t(float(i) / float(out.size() - 1) * float(all.size() - 1)))];
    out[i] = (v - lo) / std::max(60.0f, hi - lo);  // (a nearly flat route looks nearly flat)
  }
  return out;
}

Route loadRoute(const std::string& path) {
  try {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("cannot open it");
    json j;
    in >> j;
    Route r;
    r.id = std::filesystem::path(path).stem().string();
    r.name = j.value("name", "Unnamed");
    r.blurb = j.value("blurb", "");
    r.order = j.value("order", 100);
    std::string bike = j.value("bike", j.value("type", "road"));
    if (bike != "road" && bike != "mtb") throw std::runtime_error("bike \"" + bike + "\" (road or mtb)");
    r.bike = bike == "mtb" ? Bike::Mtb : Bike::Road;
    r.gentle = j.value("gentle", false);
    float elevation = j.value("start_elevation", 0.0f);
    // (A file with its segments at the top is one stage.)
    json stages = j.contains("stages") ? j["stages"] : json::array({j});
    if (stages.empty()) throw std::runtime_error("no stages");
    for (size_t i = 0; i < stages.size(); i++) {
      try {
        r.stages.push_back(stageFrom(stages[i], r, int(i), int(stages.size()), elevation));
      } catch (const std::exception& e) {
        throw std::runtime_error("stage " + std::to_string(i + 1) + ": " + e.what());
      }
      elevation += r.stages.back().heightAt(r.stages.back().length);
    }
    return r;
  } catch (const std::exception& e) {
    throw std::runtime_error("route " + path + ": " + e.what());
  }
}

std::vector<Route> loadRoutes(const std::string& dir) {
  std::vector<Route> out;
  std::error_code ec;
  std::vector<std::string> files;
  for (auto& e : std::filesystem::directory_iterator(dir, ec))
    if (e.path().extension() == ".json") files.push_back(e.path().string());
  std::sort(files.begin(), files.end());
  for (auto& f : files) {
    try {
      out.push_back(loadRoute(f));
    } catch (const std::exception& e) {
      std::printf("%s\n", e.what());
    }
  }
  std::stable_sort(out.begin(), out.end(), [](const Route& a, const Route& b) { return a.order < b.order; });
  return out;
}

const std::vector<Route>& routes() {
  static const std::vector<Route> all = loadRoutes(dataRoot() + "/courses");
  return all;
}

const Route* findRoute(const std::string& id) {
  for (auto& r : routes())
    if (r.id == id) return &r;
  return nullptr;
}
