#include "biome.h"

#include <algorithm>
#include <cmath>
#include <random>

namespace {

Color hex(unsigned v) { return {(unsigned char)(v >> 16), (unsigned char)(v >> 8), (unsigned char)v, 255}; }

Biome alpine() {
  Biome b{};
  b.id = BiomeId::Alpine, b.name = "Alpine", b.key = "alpine";
  b.grassA = hex(0x8dbb5a), b.grassB = hex(0x6c9f4b), b.grassDark = hex(0x557f43), b.meadow = hex(0xa9c766);
  b.turf = hex(0x8fa860), b.rockA = hex(0x9a958c), b.rockB = hex(0x857f77), b.snow = hex(0xf2f5f7);
  b.sand = hex(0xd8c79a), b.verge = hex(0xc9b48f);
  b.strata[0] = hex(0xb08a63), b.strata[1] = hex(0x96714f), b.strata[2] = hex(0xc4a27a), b.strata[3] = hex(0x8a6a50);
  b.waterTop = hex(0x5fb0d8);
  b.trailDirt = hex(0x775438), b.trailWorn = hex(0xa98560);
  b.trees = {"pine", 3}, b.highTrees = {"pine", 3};
  b.rocks = {"rock", 3}, b.cover = {"flowers", 2}, b.house = {"chalet", 0}, b.animal = {"cow", 0};
  b.light = Light{};
  return b;
}

Biome autumn() {
  Biome b = alpine();
  b.id = BiomeId::Autumn, b.name = "Autumn woods", b.key = "autumn";
  b.grassA = hex(0x9aa457), b.grassB = hex(0x7d8c45), b.grassDark = hex(0x6b6a3a), b.meadow = hex(0xc29a4a);
  b.turf = hex(0xb07a3e), b.verge = hex(0xa8865a);
  b.relief = 0.8f, b.mountains = 0.45f, b.lakes = 0.8f;
  b.snowLine = 400, b.treeLine = 250;
  b.trees = {"autumn", 4}, b.highTrees = {"birch", 2}, b.forest = 0.85f;
  b.cover = {"toadstool", 0}, b.house = {"cottage", 0}, b.animal = {"deer", 0}, b.animalScale = 1.1f;
  b.light.sunDir = {-0.6f, 0.5f, -0.6f};
  b.light.sunColor = {1.6f, 1.2f, 0.85f};
  b.light.skyColor = {0.45f, 0.48f, 0.58f};
  b.light.groundColor = {0.34f, 0.24f, 0.15f};
  b.light.skyTop = {132, 160, 200, 255}, b.light.skyHorizon = {240, 222, 196, 255};
  return b;
}

Biome canyon() {
  Biome b = alpine();
  b.id = BiomeId::Canyon, b.name = "Red rock canyon", b.key = "canyon";
  b.grassA = hex(0xc98a58), b.grassB = hex(0xb9764a), b.grassDark = hex(0xa5603c), b.meadow = hex(0xd9a66e);
  b.turf = hex(0xc28552), b.rockA = hex(0xb4583a), b.rockB = hex(0x9c4a30), b.sand = hex(0xe2c08c);
  b.verge = hex(0xd8aa78), b.snow = hex(0xf0e2cc);
  b.strata[0] = hex(0xc8683e), b.strata[1] = hex(0xe0a06a), b.strata[2] = hex(0xb0502f), b.strata[3] = hex(0xd88a56);
  b.waterTop = hex(0x4fb3b0);
  b.relief = 1.2f, b.mountains = 1.1f, b.lakes = 0, b.terraces = true;
  b.snowLine = 2000, b.treeLine = 400;
  b.trees = {"cactus", 2}, b.highTrees = {"cactus", 2}, b.forest = 0.22f;
  b.rocks = {"redrock", 3}, b.cover = {"scrub", 2}, b.house = {"adobe", 0}, b.animal = {};
  b.clouds = 5;
  b.trailDirt = hex(0xa85c38), b.trailWorn = hex(0xd08a5a);
  b.light.sunDir = {-0.5f, 0.7f, -0.5f};
  b.light.sunColor = {1.75f, 1.42f, 1.05f};
  b.light.skyColor = {0.42f, 0.55f, 0.74f};
  b.light.groundColor = {0.42f, 0.26f, 0.16f};
  b.light.skyTop = {84, 150, 220, 255}, b.light.skyHorizon = {246, 220, 186, 255};
  return b;
}

Biome winter() {
  Biome b = alpine();
  b.id = BiomeId::Winter, b.name = "Winter", b.key = "winter";
  b.grassA = hex(0xeef3f7), b.grassB = hex(0xdfe8f0), b.grassDark = hex(0xc9d6e2), b.meadow = hex(0xf6f8fa);
  b.turf = hex(0xe6edf3), b.rockA = hex(0x7d7f86), b.rockB = hex(0x6a6c73), b.snow = hex(0xffffff);
  b.sand = hex(0xd5dde4), b.verge = hex(0xb8b2a8);
  b.waterTop = hex(0xbfe0ee);
  b.snowy = true, b.frozen = true, b.snowLine = -2000;
  b.trailDirt = hex(0x8c7f70), b.trailWorn = hex(0xb8ab9a);
  b.trees = {"snowpine", 3}, b.highTrees = {"snowpine", 3}, b.forest = 0.85f;
  b.cover = {"sledge", 0}, b.house = {"cabin", 0}, b.animal = {"deer", 0}, b.animalScale = 1.1f;
  b.light.sunDir = {-0.62f, 0.42f, -0.6f};
  b.light.sunColor = {1.3f, 1.22f, 1.18f};
  b.light.skyColor = {0.5f, 0.6f, 0.75f};
  b.light.groundColor = {0.42f, 0.44f, 0.48f};
  b.light.skyTop = {150, 182, 218, 255}, b.light.skyHorizon = {232, 238, 246, 255};
  return b;
}

Biome coast() {
  Biome b = alpine();
  b.id = BiomeId::Coast, b.name = "Coast", b.key = "coast";
  b.grassA = hex(0x9cc062), b.grassB = hex(0x84ad55), b.grassDark = hex(0x6b9648), b.meadow = hex(0xb9cf72);
  b.turf = hex(0xa8b866), b.sand = hex(0xead8a6), b.verge = hex(0xdcc89a);
  b.rockA = hex(0xa69f92), b.rockB = hex(0x8f887c);
  b.waterTop = hex(0x3fa6cf);
  b.relief = 0.75f, b.mountains = 0, b.lakes = 0.4f, b.sea = true;
  b.snowLine = 1000, b.treeLine = 300;
  b.trees = {"palm", 2}, b.highTrees = {"pine", 3}, b.forest = 0.55f;
  b.cover = {"marram", 0}, b.house = {"beachhut", 4}, b.animal = {"sheep", 0}, b.animalScale = 1.0f;
  b.clouds = 12;
  b.light.sunColor = {1.6f, 1.45f, 1.2f};
  b.light.skyColor = {0.4f, 0.56f, 0.76f};
  b.light.groundColor = {0.32f, 0.3f, 0.24f};
  b.light.skyTop = {80, 160, 230, 255}, b.light.skyHorizon = {214, 236, 246, 255};
  return b;
}

Biome tuscany() {
  Biome b = alpine();
  b.id = BiomeId::Tuscany, b.name = "Tuscan hills", b.key = "tuscany";
  b.grassA = hex(0xa9b862), b.grassB = hex(0x93a656), b.grassDark = hex(0x7d8e4a), b.meadow = hex(0xc8c072);
  b.turf = hex(0xb9b06a), b.verge = hex(0xd9c49a), b.rockA = hex(0xc2b29a), b.rockB = hex(0xa89880);
  b.strata[0] = hex(0xc9a47a), b.strata[1] = hex(0xb58c62), b.strata[2] = hex(0xd8b88c), b.strata[3] = hex(0xa98060);
  b.relief = 0.9f, b.mountains = 0.35f, b.lakes = 0.35f, b.fields = true;
  b.snowLine = 1500, b.treeLine = 500;
  b.trees = {"olive", 2}, b.highTrees = {"cypress", 2}, b.forest = 0.45f;
  b.cover = {"haybale", 2}, b.house = {"farmhouse", 0}, b.animal = {"sheep", 0}, b.animalScale = 1.0f;
  b.clouds = 8;
  b.light.sunDir = {-0.6f, 0.5f, -0.6f};
  b.light.sunColor = {1.75f, 1.38f, 0.95f};
  b.light.skyColor = {0.44f, 0.52f, 0.66f};
  b.light.groundColor = {0.38f, 0.3f, 0.2f};
  b.light.skyTop = {110, 162, 214, 255}, b.light.skyHorizon = {246, 228, 196, 255};
  return b;
}

Biome moor() {
  Biome b = alpine();
  b.id = BiomeId::Moor, b.name = "Highland moor", b.key = "moor";
  b.grassA = hex(0x8f9a5c), b.grassB = hex(0x7a8650), b.grassDark = hex(0x646e44), b.meadow = hex(0x9fa868);
  b.turf = hex(0x8a7a52), b.verge = hex(0xa89a7c), b.waterTop = hex(0x4f8fb0);
  b.relief = 1.15f, b.mountains = 0.6f, b.lakes = 1.2f, b.heath = true;
  b.snowLine = 600, b.treeLine = -40;
  b.trees = {"hawthorn", 2}, b.highTrees = {"hawthorn", 2}, b.forest = 0.12f;
  b.cover = {"heather", 2}, b.house = {"croft", 0}, b.animal = {"sheep", 0}, b.animalScale = 1.0f;
  b.clouds = 22;
  b.light.sunDir = {-0.5f, 0.55f, -0.62f};
  b.light.sunColor = {1.35f, 1.25f, 1.1f};
  b.light.skyColor = {0.48f, 0.54f, 0.64f};
  b.light.groundColor = {0.3f, 0.28f, 0.24f};
  b.light.skyTop = {120, 146, 178, 255}, b.light.skyHorizon = {214, 222, 226, 255};
  return b;
}

// A sea of sand: dunes in long crests, bare but for dry grass and wind-cut
// rock; palms only where there is water, round an oasis or a well. Hot,
// hazy light.
Biome dunes() {
  Biome b = alpine();
  b.id = BiomeId::Dunes, b.name = "Desert dunes", b.key = "dunes";
  b.grassA = hex(0xe9c886), b.grassB = hex(0xe0b872), b.grassDark = hex(0xc99a5c), b.meadow = hex(0xefd49a);
  b.turf = hex(0xd9b074), b.rockA = hex(0xc49a6c), b.rockB = hex(0xae845a), b.sand = hex(0xf0d9a4);
  b.verge = hex(0xe2c48c), b.snow = hex(0xf4e6c4);
  b.strata[0] = hex(0xc9a070), b.strata[1] = hex(0xb48a5e), b.strata[2] = hex(0xd8b684), b.strata[3] = hex(0xa67c54);
  b.waterTop = hex(0x3fb0a6);
  b.relief = 0.45f, b.mountains = 0.22f, b.lakes = 0.42f, b.dunes = true, b.oasis = 7;
  b.snowLine = 3000, b.treeLine = 600;
  b.trees = {"datepalm", 2}, b.highTrees = {"datepalm", 2}, b.forest = 1.0f;
  b.rocks = {"sandrock", 3}, b.cover = {"dunegrass", 2}, b.house = {"kasbah", 0}, b.animal = {"camel", 0};
  b.animalScale = 1.0f;
  b.clouds = 2;
  b.trailDirt = hex(0xb98e58), b.trailWorn = hex(0xd4b07a);
  b.light.sunDir = {-0.45f, 0.78f, -0.44f};
  b.light.sunColor = {1.85f, 1.5f, 1.08f};
  b.light.skyColor = {0.5f, 0.56f, 0.66f};
  b.light.groundColor = {0.5f, 0.38f, 0.24f};
  b.light.skyTop = {96, 156, 216, 255}, b.light.skyHorizon = {244, 226, 190, 255};
  b.light.haze = 1.7f;
  return b;
}

// An island thrown up by a volcano: the cone stands over it, bare black
// lava above and thick green below, down to beaches of black sand. Steam
// rises from vents by the road and from the crater.
Biome volcano() {
  Biome b = alpine();
  b.id = BiomeId::Volcano, b.name = "Volcanic island", b.key = "volcano";
  b.grassA = hex(0x58a548), b.grassB = hex(0x47913f), b.grassDark = hex(0x357536), b.meadow = hex(0x74b552);
  b.turf = hex(0x6a8a4a), b.rockA = hex(0x4a464a), b.rockB = hex(0x38353a), b.sand = hex(0x55504f);
  b.verge = hex(0x6a625c), b.snow = hex(0xe8e4de);
  b.waterTop = hex(0x2f95c8);
  b.relief = 1.25f, b.mountains = 0, b.lakes = 0.3f, b.sea = true, b.volcano = true;
  b.snowLine = 3000, b.treeLine = 30;
  b.trees = {"palm", 2}, b.highTrees = {"treefern", 2}, b.forest = 1.0f;
  b.rocks = {"lavarock", 3}, b.cover = {"hibiscus", 2}, b.house = {"fale", 0}, b.animal = {};
  b.clouds = 9;
  b.trailDirt = hex(0x5e4e44), b.trailWorn = hex(0x7a685c);
  b.light.sunDir = {-0.5f, 0.7f, -0.5f};
  b.light.sunColor = {1.7f, 1.48f, 1.18f};
  b.light.skyColor = {0.4f, 0.56f, 0.76f};
  b.light.groundColor = {0.26f, 0.3f, 0.22f};
  b.light.skyTop = {70, 150, 226, 255}, b.light.skyHorizon = {220, 232, 236, 255};
  b.light.haze = 1.15f;
  return b;
}

// Rainforest: steep green country under a thick canopy, giants standing
// through it, ferns to the road's edge, waterfalls down every cliff and
// mist hanging in the valleys.
Biome rainforest() {
  Biome b = alpine();
  b.id = BiomeId::Rainforest, b.name = "Rainforest", b.key = "rainforest";
  b.grassA = hex(0x4f9a46), b.grassB = hex(0x3f873e), b.grassDark = hex(0x2f6c36), b.meadow = hex(0x66ab4c);
  b.turf = hex(0x5a8a48), b.rockA = hex(0x6f7468), b.rockB = hex(0x5a6056), b.sand = hex(0xb9a67c);
  b.verge = hex(0x8a7a5c), b.snow = hex(0xe6eee6);
  b.waterTop = hex(0x4f9f8f);
  b.relief = 1.15f, b.mountains = 0.6f, b.lakes = 0.9f, b.falls = true;
  b.snowLine = 3000, b.treeLine = 900;
  b.trees = {"jungle", 3}, b.highTrees = {"kapok", 2}, b.forest = 1.15f;
  b.rocks = {"mossrock", 3}, b.cover = {"junglefern", 2}, b.house = {"longhouse", 0}, b.animal = {};
  b.clouds = 20;
  b.trailDirt = hex(0x6a4e38), b.trailWorn = hex(0x86684a);
  b.light.sunDir = {-0.45f, 0.72f, -0.52f};
  b.light.sunColor = {1.35f, 1.3f, 1.1f};
  b.light.skyColor = {0.5f, 0.6f, 0.62f};
  b.light.groundColor = {0.2f, 0.3f, 0.2f};
  b.light.skyTop = {120, 168, 196, 255}, b.light.skyHorizon = {222, 234, 226, 255};
  b.light.haze = 2.3f;
  return b;
}

// Savanna: a wide plain of gold grass under a big sky, flat-topped
// acacias dotted across it, granite kopjes, red earth, and herds grazing
// a long way off.
Biome savanna() {
  Biome b = alpine();
  b.id = BiomeId::Savanna, b.name = "Savanna", b.key = "savanna";
  b.grassA = hex(0xcdb968), b.grassB = hex(0xbfa95a), b.grassDark = hex(0xa8934e), b.meadow = hex(0xd9c878);
  b.turf = hex(0xb39a58), b.rockA = hex(0xa8947a), b.rockB = hex(0x8f7c66), b.sand = hex(0xc98a5a);
  b.verge = hex(0xc0825a), b.snow = hex(0xe6dcc0);
  b.strata[0] = hex(0xb09a7c), b.strata[1] = hex(0x9c866c), b.strata[2] = hex(0xbfa888), b.strata[3] = hex(0x8a7660);
  b.waterTop = hex(0x6fa3a8);
  b.relief = 0.3f, b.mountains = 0.22f, b.lakes = 0.6f;
  b.snowLine = 3000, b.treeLine = 900;
  b.trees = {"acacia", 3}, b.highTrees = {"acacia", 3}, b.forest = 0.13f;
  b.rocks = {"kopje", 3}, b.cover = {"savgrass", 2}, b.house = {"rondavel", 0}, b.animal = {};
  b.clouds = 9;
  b.trailDirt = hex(0xb5683c), b.trailWorn = hex(0xcf8656);
  b.light.sunDir = {-0.62f, 0.5f, -0.6f};
  b.light.sunColor = {1.6f, 1.38f, 1.0f};
  b.light.skyColor = {0.5f, 0.56f, 0.66f};
  b.light.groundColor = {0.36f, 0.3f, 0.2f};
  b.light.skyTop = {96, 150, 214, 255}, b.light.skyHorizon = {240, 226, 190, 255};
  b.light.haze = 1.35f;
  return b;
}

// Fjords: steep green slopes and dark rock falling into deep, dark water,
// snow on the tops, mountains straight up out of the far shore; birches
// by the water, red wooden houses, waterfalls.
Biome fjord() {
  Biome b = alpine();
  b.id = BiomeId::Fjord, b.name = "Fjords", b.key = "fjord";
  b.grassA = hex(0x62a054), b.grassB = hex(0x528e4a), b.grassDark = hex(0x3f7440), b.meadow = hex(0x82b45c);
  b.turf = hex(0x6e8e52), b.rockA = hex(0x70747a), b.rockB = hex(0x565a62), b.sand = hex(0x8c8c88);
  b.verge = hex(0x928c7e);
  b.strata[0] = hex(0x6a6e74), b.strata[1] = hex(0x5a5e66), b.strata[2] = hex(0x7a7e84), b.strata[3] = hex(0x4e525a);
  b.waterTop = hex(0x12303f);
  b.relief = 1.35f, b.mountains = 1.1f, b.lakes = 0.5f, b.sea = true, b.fjord = true, b.falls = true;
  b.snowLine = 130, b.treeLine = 40;
  b.trees = {"tree", 3}, b.highTrees = {"pine", 3}, b.forest = 0.7f;
  b.cover = {"lupin", 2}, b.house = {"fjordhouse", 3}, b.animal = {"sheep", 0}, b.animalScale = 1.0f;
  b.clouds = 22;
  b.light.sunDir = {-0.55f, 0.5f, -0.6f};
  b.light.sunColor = {1.38f, 1.32f, 1.2f};
  b.light.skyColor = {0.45f, 0.55f, 0.7f};
  b.light.groundColor = {0.25f, 0.28f, 0.26f};
  b.light.skyTop = {96, 140, 190, 255}, b.light.skyHorizon = {208, 222, 232, 255};
  b.light.haze = 1.25f;
  return b;
}

// Provence in July: lavender in rows to the foot of pale limestone hills,
// vineyards and wheat between, umbrella pines and olives, stone farmhouses
// with blue shutters, a hard blue sky.
Biome provence() {
  Biome b = tuscany();
  b.id = BiomeId::Provence, b.name = "Provence lavender", b.key = "provence";
  b.grassA = hex(0xb2b668), b.grassB = hex(0x9ea85a), b.grassDark = hex(0x84904c), b.meadow = hex(0xcdc67a);
  b.turf = hex(0xbdb478), b.verge = hex(0xe2d6b6), b.rockA = hex(0xdad2be), b.rockB = hex(0xc2baa6);
  b.strata[0] = hex(0xe0d6c0), b.strata[1] = hex(0xcabfa6), b.strata[2] = hex(0xeae2ce), b.strata[3] = hex(0xb8ad94);
  b.trailDirt = hex(0xb98a5c), b.trailWorn = hex(0xd9b98a);  // the ochre of Roussillon
  b.relief = 0.75f, b.mountains = 0.5f, b.lakes = 0.2f, b.fields = true, b.lavender = true;
  b.snowLine = 1500, b.treeLine = 500;
  b.trees = {"olive", 2}, b.highTrees = {"stonepine", 2}, b.forest = 0.32f;
  b.cover = {"poppy", 2}, b.house = {"mas", 2}, b.animal = {"sheep", 0}, b.animalScale = 1.0f;
  b.clouds = 4;
  b.light.sunDir = {-0.5f, 0.66f, -0.55f};
  b.light.sunColor = {1.8f, 1.5f, 1.12f};
  b.light.skyColor = {0.42f, 0.54f, 0.78f};
  b.light.groundColor = {0.38f, 0.32f, 0.26f};
  b.light.skyTop = {62, 132, 224, 255}, b.light.skyHorizon = {222, 226, 226, 255};
  return b;
}

// A valley in Japan in the week the cherries flower: blossom along the
// road and the river, cedars dark on the hills above, bamboo, farmhouses
// under thatch and tile, a temple and its pagoda, snow still on the peaks.
Biome sakura() {
  Biome b = alpine();
  b.id = BiomeId::Sakura, b.name = "Cherry blossom valley", b.key = "sakura";
  b.grassA = hex(0x86c065), b.grassB = hex(0x74b05a), b.grassDark = hex(0x5a964c), b.meadow = hex(0xa6d274);
  b.turf = hex(0x8aa868), b.verge = hex(0xb8b49c), b.rockA = hex(0x8c8e8a), b.rockB = hex(0x70746e);
  b.relief = 1.05f, b.mountains = 0.95f, b.lakes = 0.45f, b.petals = true;
  b.snowLine = 380, b.treeLine = 230;
  b.trees = {"sakura", 3}, b.highTrees = {"cedar", 2}, b.forest = 0.66f;
  b.cover = {"azalea", 2}, b.house = {"minka", 2}, b.animal = {"deer", 0}, b.animalScale = 1.0f;
  b.clouds = 12;
  b.light.sunDir = {-0.55f, 0.55f, -0.6f};
  b.light.sunColor = {1.5f, 1.38f, 1.26f};
  b.light.skyColor = {0.48f, 0.56f, 0.72f};
  b.light.groundColor = {0.32f, 0.3f, 0.28f};
  b.light.skyTop = {110, 166, 226, 255}, b.light.skyHorizon = {242, 228, 230, 255};
  b.light.haze = 1.3f;
  return b;
}

// A city at night: dark streets under lamps, shopfronts and signs lit in
// pink and blue, blocks of flats with a window lit here and there
// stepping up behind them to towers, a purple glow on the sky.
Biome neon() {
  Biome b = alpine();
  b.id = BiomeId::Neon, b.name = "Neon city at night", b.key = "neon";
  b.grassA = hex(0x3c4450), b.grassB = hex(0x343c48), b.grassDark = hex(0x2a303a), b.meadow = hex(0x3a5446);
  b.turf = hex(0x38404a), b.verge = hex(0x5a5e68), b.rockA = hex(0x4a4e58), b.rockB = hex(0x3a3e48), b.sand = hex(0x4a4a50);
  b.strata[0] = hex(0x444852), b.strata[1] = hex(0x3a3e48), b.strata[2] = hex(0x4e525c), b.strata[3] = hex(0x34383f);
  b.waterTop = hex(0x1a2244);
  b.trailDirt = hex(0x50525c), b.trailWorn = hex(0x7c7e88);  // gravel
  b.relief = 0.3f, b.mountains = 0.25f, b.lakes = 0.25f, b.city = true;
  b.snowLine = 4000, b.treeLine = 1000;
  b.trees = {"tree", 3}, b.highTrees = {"tree", 3}, b.forest = 0.1f;
  b.cover = {}, b.house = {"shop", 3}, b.animal = {};
  b.clouds = 0;
  b.light.sunDir = {-0.35f, 0.8f, -0.45f};  // the moon, high
  b.light.sunColor = {0.42f, 0.48f, 0.74f};
  b.light.skyColor = {0.2f, 0.21f, 0.42f};
  b.light.groundColor = {0.22f, 0.12f, 0.24f};  // the signs, off the wet street
  b.light.skyTop = {8, 10, 34, 255}, b.light.skyHorizon = {70, 38, 96, 255};
  b.light.haze = 1.2f, b.light.glow = 1;
  return b;
}

const Biome* table() {
  static const Biome t[kBiomeCount] = {alpine(), autumn(), canyon(), winter(), coast(), tuscany(), moor(), dunes(), volcano(), rainforest(), savanna(), fjord(), provence(), sakura(), neon()};
  return t;
}

}  // namespace

std::string PropSet::pick(float r) const {
  if (variants <= 0) return name;
  int k = std::clamp(int(r * float(variants)), 0, variants - 1);
  return name + "_" + std::to_string(k);
}

const Biome& biome(BiomeId id) { return table()[std::clamp(int(id), 0, kBiomeCount - 1)]; }
const char* biomeKey(BiomeId id) { return biome(id).key; }

bool biomeFromKey(const std::string& key, BiomeId* out) {
  for (int i = 0; i < kBiomeCount; i++)
    if (key == table()[i].key) {
      *out = BiomeId(i);
      return true;
    }
  return false;
}

BiomeId stageBiome(int scenery, unsigned rideSeed, int index) {
  if (scenery >= 1 && scenery <= kBiomeCount) return BiomeId(scenery - 1);
  // Mixed: walk a shuffled order of every biome, reshuffling each lap so
  // the same one never comes twice running.
  int lap = index / kBiomeCount, at = index % kBiomeCount;
  std::vector<int> o(kBiomeCount);
  int prevLast = -1;
  for (int l = 0; l <= lap; l++) {
    for (int i = 0; i < kBiomeCount; i++) o[size_t(i)] = i;
    std::mt19937 rng(rideSeed * 2654435761u + unsigned(l) * 40503u + 11u);
    // std::shuffle's algorithm isn't fixed by the standard; this is, so a
    // ride's biomes are the same on every build.
    for (int i = kBiomeCount - 1; i > 0; i--) std::swap(o[size_t(i)], o[rng() % unsigned(i + 1)]);
    // Don't start a lap with the biome the last one ended on.
    if (o.front() == prevLast) std::swap(o.front(), o.back());
    prevLast = o.back();
  }
  return BiomeId(o[size_t(at)]);
}

std::string climbName(BiomeId id, unsigned seed) {
  // Plain ASCII: the HUD font has no accents.
  static const char* kNames[kBiomeCount][8] = {
      {},
      {"Beech Hanger", "Oakwood Hill", "Foxholes Bank", "Kingswood Climb", "Bramble Edge", "Owl Wood Hill",
       "Hazel Hollow", "Chestnut Ride"},
      {"Red Rock Pass", "Coyote Mesa", "Slickrock Rim", "Hoodoo Ridge", "Lizard Butte", "Painted Wall",
       "Juniper Notch", "Sandstone Saddle"},
      {"Frostpeak Pass", "Snowdrift Col", "Icefall Ridge", "Polar Saddle", "Whiteout Hill", "Glacier Gap",
       "Pinecone Pass", "Blizzard Brow"},
      {"Gull Head", "Lighthouse Hill", "Cap Bleu", "Smugglers Climb", "Seal Point", "Cliff Top Road",
       "Saltwind Rise", "Kestrel Head"},
      {"Passo del Cipresso", "Monte Uliveto", "Colle del Vino", "Poggio del Sole", "Passo del Grano",
       "Monte Girasole", "Colle Rosso", "Poggio Antico"},
      {"Heather Pike", "Black Fell", "Curlew Moss", "Stag Brow", "Grey Mare Rigg", "Bog Hall Bank",
       "Windy Knott", "Peat Moss Edge"},
      {"Camel Pass", "Erg Tamra", "Jebel Sirocco", "Oasis Ridge", "Scorpion Col", "Dune of the Moon",
       "Caravan Gap", "Mirage Hill"},
      {"Crater Road", "Cinder Cone", "Lava Tongue Climb", "Mount Ember", "Black Sand Rise", "Fumarole Pass",
       "Obsidian Ridge", "Ash Col"},
      {"Toucan Ridge", "Cloud Forest Road", "Jaguar Pass", "Mist Falls Climb", "Orchid Hill", "Howler Gap",
       "Canopy Col", "Liana Rise"},
      {"Acacia Rise", "Kopje Road", "Baobab Hill", "Lion Rock", "Zebra Crossing Climb", "Red Earth Rise",
       "Giraffe Gap", "Waterhole Hill"},
      {"Troll Ladder", "Eagle Road", "Fjord View Climb", "Stave Church Hill", "Waterfall Bends", "Glacier Gap",
       "North Cape Rise", "Seter Pass"},
      {"Col de la Lavande", "Mont Mistral", "Montee des Cigales", "Cote des Oliviers", "Ochre Cliffs Climb", "Windmill Hill",
       "Col du Berger", "Giant of Provence"},
      {"Blossom Pass", "Thousand Gates Climb", "Cedar Shrine Road", "Pagoda Hill", "Crane Ridge", "Tea Field Rise",
       "Moon Bridge Climb", "Snow Monkey Pass"},
      {"Skyline Drive", "Neon Heights", "Midnight Hill", "Arcade Rise", "Overpass Climb", "Radio Tower Road",
       "Lantern Street Climb", "Last Train Hill"},
  };
  if (id == BiomeId::Alpine) return "";
  return kNames[int(id)][seed % 8];
}

std::vector<Segment> trailify(const std::vector<Segment>& segs, unsigned seed) {
  std::mt19937 rng(seed * 7u + 3u);
  std::uniform_real_distribution<float> u(0, 1);
  std::vector<Segment> out;
  for (const Segment& s : segs) {
    float left = s.length;
    bool up = u(rng) < 0.5f;
    while (left > 0) {
      // A pair: the same length steeper then easier (or the other way).
      float piece = 30 + 85 * u(rng);
      if (left < 2 * piece + 60) piece = left / 2;
      if (piece < 25) {  // too short to split: keep it as it is
        Segment t = s;
        t.length = left;
        out.push_back(t);
        break;
      }
      float j = 1.5f + 3.0f * u(rng);
      // Keep both halves inside what a trainer can sensibly do.
      j = std::min({j, 15.0f - s.grade, s.grade + 12.0f});
      j = std::max(0.0f, j);
      for (int k = 0; k < 2; k++) {
        Segment t = s;
        t.length = piece;
        t.grade = s.grade + ((k == 0) == up ? j : -j);
        out.push_back(t);
      }
      left -= 2 * piece;
      up = !up;
    }
  }
  return out;
}

int trailGrade(const Course& c, float s, float span) {
  float steepest = 0;
  for (float a = std::max(0.0f, s); a + 50 <= std::min(c.length, s + span); a += 10)
    steepest = std::max(steepest, (c.heightAt(a + 50) - c.heightAt(a)) / 50 * 100);
  return steepest < 4 ? 0 : steepest < 7.5f ? 1 : steepest < 11 ? 2 : 3;
}
