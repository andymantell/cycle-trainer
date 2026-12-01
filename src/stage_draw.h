#pragma once
// Drawing a stage for one of the renderer's passes, and the ghost's chip
// on the riding HUD.
#include <string>

#include "ghost.h"
#include "hud.h"
#include "raylib.h"
#include "raymath.h"
#include "renderer.h"
#include "ride.h"
#include "rider.h"
#include "stage.h"
#include "view.h"

struct BlockView {
  Vector3 centre;
  float size;
};
// The middle of a stage's block of land, and how wide it is.
BlockView blockOf(const Stage& st);

// What the camera changes about what a frame draws.
struct ViewTuning {
  float lodDistance = kLodDistance, sceneryReach = 1e9f, farShadow = kFarShadowDistance;
  bool drawRider = true;
};

// Triangles sent to the GPU, per pass, since the last reset (for --bench).
extern long gDrawn[2];

// The ghost rider, when there's one to draw this frame.
struct GhostDraw {
  bool on = false;
  const Rider* rider = nullptr;
  Ride ride;
  Matrix bike = MatrixIdentity();
};

// One pass (shadow or scene) of a stage: the land and scenery tiles in view
// at the detail their distance calls for, the horizon, water, clouds, the
// rider and the ghost.
void drawStage(Stage& st, Renderer& r, Material& mat, Pass pass, const Camera3D& cam, float viewRadius, float clock,
               const Rider* rider, const Ride* ride, Matrix bike, const std::string& lod, const ViewTuning& tune,
               const GhostDraw& ghost);

// How far ahead of the ghost (or behind), under the ride totals.
// And where it is on the stage's profile along the bottom (laid out as Hud::draw lays it).
// `top`: where the chip goes, px; 0 for its usual place (under the ride totals).
void drawGhostChip(const Hud& hud, const GhostTrace& g, const Ride& ride, const Course& c, float stageStart, float top = 0);
