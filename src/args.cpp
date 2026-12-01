#include "args.h"

#include <algorithm>
#include <cstdio>

Args parseArgs(int argc, char** argv) {
  Args a;
  for (int i = 1; i < argc; i++) {
    std::string s = argv[i];
    auto next = [&]() { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
    if (s == "--shot") a.shot = next();
    else if (s == "--secs") a.secs = std::stof(next());
    else if (s == "--at") a.at = std::stof(next());
    else if (s == "--mode") a.mode = next();
    else if (s == "--route") a.route = next(), a.mode = "classic";
    else if (s == "--stage") a.stage = std::max(1, std::stoi(next()));
    else if (s == "--seed") a.seed = unsigned(std::stoul(next()));
    else if (s == "--bike") a.bike = next();
    else if (s == "--obstacles") a.obstacles = next();
    else if (s == "--biome") a.biome = next();
    else if (s == "--view") a.view = next();
    else if (s == "--camera") a.camera = next();
    else if (s == "--zoom") a.zoom = std::stof(next());
    else if (s == "--size") std::sscanf(next().c_str(), "%dx%d", &a.w, &a.h);
    else if (s == "--windowed") a.windowed = true;
    else if (s == "--low") a.quality = "low";
    else if (s == "--quality") a.quality = next();
    else if (s == "--msaa") a.msaa = std::max(0, std::stoi(next()));
    else if (s == "--shading") a.shading = next();
    else if (s == "--no-update") a.noUpdate = true;
    else if (s == "--fps") a.fps = true;
    else if (s == "--fake") a.fake = true;
    else if (s == "--no-sound") a.noSound = true;
    else if (s == "--ghost") a.ghost = true;
    else if (s == "--screen") a.screen = std::stoi(next());
    else if (s == "--model") a.model = next();
    else if (s == "--yaw") a.yaw = std::stof(next());
    else if (s == "--pitch") a.pitch = std::stof(next());
    else if (s == "--lod") a.lod = next();
    else if (s == "--difficulty") a.difficulty = std::stoi(next());
    else if (s == "--trainer-mode") a.trainerMode = next();
    else if (s == "--bench" && i + 1 < argc && std::string(argv[i + 1]) == "tour") a.bench = 1, a.benchTour = true, i++;
    else if (s == "--bench") a.bench = (i + 1 < argc && argv[i + 1][0] != '-') ? std::stof(next()) : 30;
  }
  return a;
}
