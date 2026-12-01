// Named routes: fixed, hand-laid rides with a start, places along the way
// and a finish line, each in a file under courses/. Where the generated
// rides leave the land to the seed, a route's stages say what the road
// passes through (course.h's Curation): its villages and gorges, where the
// streams cross, which landmarks stand where, runs of things along the
// road, pieces of geology, and what each place is called.
//
// A route is two or three stages (one block of land each), ridden in
// order; after the finish line the road carries on as a free ride in the
// same country. No GL: safe anywhere.
#pragma once
#include <string>
#include <vector>

#include "course.h"

struct Route {
  std::string id;     // the file's name without .json: what a profile keeps
  std::string name, blurb;
  int order = 100;    // where it comes on the ride screen, low first
  Bike bike = Bike::Road;
  bool gentle = false;  // short and easy: a good first route for a young rider
  // The stages as ridden: profile made (a trail's broken into pitches),
  // each starting at the height the one before ended, plan set.
  std::vector<Course> stages;

  float length() const;  // metres, start to finish line
  float gain() const;    // metres climbed to the finish line
  BiomeId biome() const { return stages.empty() ? BiomeId::Alpine : stages.front().biome; }
  // n heights along the route, 0..1 between its lowest and highest, for a sketch of it.
  std::vector<float> sketch(int n) const;
};

// Throws std::runtime_error (naming the file) if it can't be read or
// something in it doesn't make sense.
Route loadRoute(const std::string& path);
// Every route in a folder, in order; a file that won't load is left out
// (and said on stdout).
std::vector<Route> loadRoutes(const std::string& dir);
// The game's own (dataRoot()/courses), read once.
const std::vector<Route>& routes();
const Route* findRoute(const std::string& id);
// The first course: what a ride with no route chosen gets.
constexpr const char* kFirstRoute = "col_des_marmottes";
