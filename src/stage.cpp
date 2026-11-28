#include "stage.h"

#include <chrono>

void Stage::upload() {
  if (uploaded) return;
  terrain->upload();
  scenery.upload();
  uploaded = true;
}

void Stage::unload() {
  if (!uploaded) return;
  terrain->unload();
  scenery.unload();
  uploaded = false;
}

std::unique_ptr<Stage> buildStage(Course course, int index) {
  auto t0 = std::chrono::steady_clock::now();
  auto st = std::make_unique<Stage>();
  st->index = index;
  st->course = std::move(course);
  st->road = buildRoad(st->course, 160, 160);
  st->terrain = std::make_unique<Terrain>(st->course, st->road);
  st->scenery = buildScenery(st->course, st->road, *st->terrain);
  st->buildMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
  return st;
}

std::future<std::unique_ptr<Stage>> buildStageAsync(Course course, int index) {
  return std::async(std::launch::async, [c = std::move(course), index]() mutable { return buildStage(std::move(c), index); });
}

std::string colName(unsigned seed) {
  // Invented names, kept to plain ASCII (the HUD font has no accents).
  static const char* kFirst[] = {"Col des", "Col du", "Passo dello", "Col de la", "Colle del", "Col d'"};
  static const char* kSecond[][6] = {
      {"Marmottes", "Aigles", "Sapins", "Trois Lacs", "Vaches", "Chamois"},
      {"Loup", "Lac Vert", "Grand Pin", "Rocher Blanc", "Mont Doux", "Vent"},
      {"Stambecco", "Larice", "Scoiattolo", "Sole", "Falco", "Ghiaccio"},
      {"Croix", "Combe", "Bergerie", "Source", "Cascade", "Marmotte"},
      {"Lupo", "Cervo", "Aquila", "Pino", "Lago", "Vento"},
      {"Arpette", "Aiguille", "Alpage", "Ombre", "Ours", "Orage"},
  };
  unsigned a = seed % 6, b = (seed / 6) % 6;
  std::string first = kFirst[a];
  return first + (first.back() == '\'' ? "" : " ") + kSecond[a][b];
}
