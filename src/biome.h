// Biomes and bikes. A biome is everything that makes a stage look like a
// particular kind of place: how the land is shaped (alpine valleys, red
// rock terraces, an island in the sea), its colours, which trees, houses,
// animals and odd bits of furniture stand on it, and the light. A ride can
// stay in one biome or move through them, a new one each stage.
//
// The bike is the other choice: a road bike on tarmac, or a mountain bike
// on singletrack, a line of dirt a foot wide that weaves through the trees,
// folds into tight switchbacks, banks its bends and is waymarked like a
// trail centre. Its grades are
// broken into short punchy pitches round the same average, and dirt and an
// upright position cost more watts for the same speed.
#pragma once
#include <string>
#include <vector>

#include "course.h"
#include "raylib.h"
#include "renderer.h"

constexpr int kBiomeCount = 15;  // BiomeId and Bike are in course.h

// One kind of prop: `variants` models named name_0..name_{n-1}, or just
// `name` when variants is 0.
struct PropSet {
  std::string name;
  int variants = 0;
  std::string pick(float r) const;  // r in [0, 1)
  bool empty() const { return name.empty(); }
};

struct Biome {
  BiomeId id;
  const char* name;  // "Autumn woods"
  const char* key;   // "autumn", for --biome

  // The land.
  Color grassA, grassB, grassDark, meadow, turf, rockA, rockB, snow, sand, verge;
  Color strata[4], waterTop;  // strata: the bands in cliff faces
  float relief = 1;     // hills away from the road
  float mountains = 1;  // the mountains at the block's edges
  float lakes = 1;      // how readily hollows fill with water
  float snowLine = 0, treeLine = 0;  // metres added to the alpine lines
  bool snowy = false;     // snow lies everywhere but cliffs and the road
  bool frozen = false;    // lakes are ice: no ripples
  bool terraces = false;  // red rock: the land steps in cliffs and ledges
  bool sea = false;       // the block's edges fall away into the sea
  bool fields = false;    // a patchwork of fields on the gentle ground
  bool heath = false;     // purple and brown heather patches
  bool dunes = false;     // sand dunes: long crests across the wind, sharp on the lee side
  bool volcano = false;   // a volcano on the island and another out at sea (shapes.h)
  bool lavender = false;  // with fields: most of them lavender, the rest vines, wheat and sunflowers
  bool petals = false;    // fallen blossom: the grass is pink in drifts
  bool city = false;      // a city by the road, its blocks stepping up away from it; lamps along the street
  bool fjord = false;     // with sea: across a reach of water the land stands straight up into mountains (shapes.h)
  bool falls = false;     // waterfalls down the steep ground by the road
  float oasis = 0;        // > 0: trees only grow within this many metres above the water
  Color trailDirt, trailWorn;  // a mountain bike trail's surface and its worn line

  // Scenery.
  PropSet trees, highTrees;  // lowland, and towards the tree line
  float forest = 1;          // tree density
  PropSet rocks, cover, house, animal;
  float animalScale = 1.2f;
  int clouds = 16;

  Light light;
};

const Biome& biome(BiomeId id);
const char* biomeKey(BiomeId id);
bool biomeFromKey(const std::string& key, BiomeId* out);

// Which biome stage `index` of a ride is in. scenery 0 is "Mixed": every
// stage somewhere new, never the same twice running (the first is random
// from the ride's seed). scenery 1..kBiomeCount fixes it.
BiomeId stageBiome(int scenery, unsigned rideSeed, int index);

// A made-up name for a climb in this biome (Alpine keeps colName).
std::string climbName(BiomeId id, unsigned seed);

// Trail-centre grades: each segment broken into pitches of 30 to 115 m,
// alternately steeper and easier than its grade by up to 4.5%, in pairs of
// equal length so the climbing (and so the work) stays the same. Labels and
// effort flags are kept.
std::vector<Segment> trailify(const std::vector<Segment>& segs, unsigned seed);

// A trail-centre grade for the trail from s over the next `span` metres,
// by its steepest 50 m: 0 green, 1 blue, 2 red, 3 black.
int trailGrade(const Course& c, float s, float span);
