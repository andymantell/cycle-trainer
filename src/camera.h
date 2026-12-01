// The riding cameras: the tilt-shift diorama (the rider from high up the
// hillside, through a long lens), a chase camera just behind the rider (the
// default, see kDefaultCam), and first person from the rider's eyes. C
// cycles them while riding; each profile keeps the one it last used.
//
// Plain maths on the road, no GL, so the tests can check where each
// camera sits and what it would draw.
#pragma once
#include <functional>
#include <string>

#include "raylib.h"
#include "road.h"

enum class CamMode { Diorama, Chase, Cockpit };
constexpr int kCamModes = 3;
// What a new profile rides with: third person, just behind the rider.
constexpr CamMode kDefaultCam = CamMode::Chase;

// For the toast and the profile screen.
inline const char* camName(CamMode m) {
  return m == CamMode::Chase ? "Chase" : m == CamMode::Cockpit ? "First person" : "Diorama";
}
// For --camera and profiles.json.
inline const char* camKey(CamMode m) {
  return m == CamMode::Chase ? "chase" : m == CamMode::Cockpit ? "cockpit" : "diorama";
}
// Also takes first / third (person).
inline bool camFromKey(const std::string& key, CamMode* out) {
  for (int i = 0; i < kCamModes; i++)
    if (key == camKey(CamMode(i))) return *out = CamMode(i), true;
  if (key == "first" || key == "first-person") return *out = CamMode::Cockpit, true;
  if (key == "third" || key == "third-person") return *out = CamMode::Chase, true;
  return false;
}
inline CamMode nextCam(CamMode m) { return CamMode((int(m) + 1) % kCamModes); }
inline bool onTheRoad(CamMode m) { return m != CamMode::Diorama; }  // chase and first person

// Field of view (vertical, degrees). The diorama's is a long lens.
constexpr float kDioramaFov = 18;
constexpr float kChaseFov = 55;
constexpr float kCockpitFov = 68;

// First person looks the way the bike is going, turned into the bend over
// the next few metres, but never more than this far off the bike's line
// (degrees), however tight the switchback.
constexpr float kCockpitLookAhead = 8;  // metres
constexpr float kCockpitTurnIn = 30;

// Where a camera on the road wants to be at this moment: the eye, what it
// looks at, and its lens.
struct CamShot {
  Vector3 eye{}, target{};
  float fovy = kDioramaFov;
};

// Over singletrack the diorama keeps its line of sight to the rider clear
// of trees for this many metres round it.
constexpr float kPeekRadius = 2.6f;

// Height of the ground at (x, z), to keep the chase camera above it.
using GroundFn = std::function<float(float, float)>;

// The chase or first-person shot with the rider at s on the road, at
// riderPos (where the bike's wheels are: the lane it rides). zoom (the
// mouse wheel) moves the chase camera nearer or further; first person
// ignores it.
CamShot roadShot(CamMode m, const Road& road, float s, Vector3 riderPos, float zoom, const GroundFn& ground);

// Follows a shot smoothly: the eye fast enough to stay with the rider, the
// view ahead a little slower, so bends and bumps don't jolt it.
struct RoadRig {
  CamShot shot;
  bool snapped = false;
  void follow(const CamShot& want, CamMode m, float dt);
};

// Level of detail for a lens: full detail out to where a tree drawn as its
// far stand-in is as small on screen as it is at kLodDistance through the
// diorama's long lens, but never closer than kLodMin (where the full
// detail is streamed in anyway).
constexpr float kLodMin = 300;
float lodDistanceFor(float fovy);

// How far a camera on the road draws the scenery: past this it is mostly
// haze and a few pixels a tree (the land itself goes on to the horizon).
constexpr float kRoadSceneryReach = 2500;

// The depth range and the haze the renderer uses. The diorama's come from
// how far the camera is from what it looks at; the cameras on the road
// see from a metre or two to the horizon.
struct DepthRange {
  float nearPlane = 1, farPlane = 60000, fogStart = 0, fogEnd = 0;
};
DepthRange dioramaDepth(float camDistance);
DepthRange roadDepth(CamMode m);
DepthRange lerpDepth(const DepthRange& a, const DepthRange& b, float t);
