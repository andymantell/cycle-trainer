// What a frame draws of a stage: tiles out of reach of the camera or out
// of the pass's view are skipped, and tiles far from the camera draw their
// far stand-ins. Plain maths, no GL, so the stats tool and the tests count
// exactly what the game would draw.
#pragma once
#include <vector>

#include "meshes.h"
#include "raylib.h"

// What stands on the land throws short shadows (the land itself can throw
// long ones), so in the shadow pass a scenery tile is only worth drawing
// if it is within a shadow's length of what the camera sees.
constexpr float kShadowReach = 20;

// Seen from further off than this, scenery throws no shadow: a tree's
// shadow is then a texel or two of a shadow map spread over the whole
// block, and the overview looks the same without them (checked in
// screenshots), for half the cost of drawing the far layer.
constexpr float kFarShadowDistance = 1600;

struct TileView {
  Matrix viewProj{};     // this pass's: the camera's, or the sun's for the shadow map
  Matrix camViewProj{};  // the camera's, for the shadow pass's reach test
  bool shadow = false;
  Vector3 target{};      // tiles further than viewRadius from it (in x and z) are skipped
  float viewRadius = 1e9f;
  Vector3 eye{};         // the camera: level of detail is measured from it in both passes
  float lodDistance = kLodDistance;
  float sceneryReach = 1e9f;  // scenery further than this from the eye is skipped (the land never is)
  float farShadow = kFarShadowDistance;  // far scenery past this casts no shadow (the render quality sets it)
  bool forceFar = false, forceNear = false;  // --lod far / near, to compare
};

// The view-projection BeginMode3D sets up for this camera, with the clip
// planes the renderer uses.
Matrix viewProjOf(const Camera3D& cam, float aspect, double nearPlane = 1.0, double farPlane = 20000.0);

// Distance from p to the nearest point of the box.
float distanceTo(const BoundingBox& b, Vector3 p);

// The mesh to draw for a tile in this view, or null. scenery: a tile that
// stands on the land (the shadow pass keeps only those near the view).
const Mesh* tileMesh(const Tile& t, const TileView& v, bool scenery);

// How many vertices a pass would draw from these tiles.
long drawnVertices(const std::vector<Tile>& tiles, const TileView& v, bool scenery);
