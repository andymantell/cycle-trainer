#include "camera.h"

#include <algorithm>
#include <cmath>

#include "meshes.h"
#include "raymath.h"

CamShot roadShot(CamMode m, const Road& road, float s, Vector3 riderPos, float zoom, const GroundFn& ground) {
  RoadPoint rp = road.at(s);
  // The lane the rider is in, so the camera stays in it round the bends.
  float lane = Vector3DotProduct(Vector3Subtract(riderPos, rp.pos), rp.right);
  auto onRoad = [&](float at, float up) {
    RoadPoint q = road.at(at);
    Vector3 p = Vector3Add(q.pos, Vector3Scale(q.right, lane));
    p.y += up;
    return p;
  };
  CamShot c;
  if (m == CamMode::Cockpit) {
    // The rider's eyes: over the bars, looking the way the bike is going,
    // turned a little into the bend just ahead. Not at a point far down the
    // road: round a singletrack switchback that is off to the side, or
    // behind. The height of the road further on still tips the view up the
    // climbs and down the descents.
    c.eye = Vector3Add(riderPos, Vector3Add(Vector3Scale(rp.forward, 0.35f), {0, 1.45f, 0}));
    Vector3 ahead{};
    for (int k = 1; k <= int(kCockpitLookAhead); k++) ahead = Vector3Add(ahead, road.at(s + k).forward);
    ahead.y = 0;
    Vector3 dir = Vector3Length(ahead) > 1e-3f ? Vector3Normalize(ahead) : rp.forward;
    float turn = std::atan2(Vector3DotProduct(dir, rp.right), Vector3DotProduct(dir, rp.forward));
    turn = std::clamp(turn, -kCockpitTurnIn * DEG2RAD, kCockpitTurnIn * DEG2RAD);
    dir = Vector3Add(Vector3Scale(rp.forward, std::cos(turn)), Vector3Scale(rp.right, std::sin(turn)));
    c.target = Vector3Add(c.eye, Vector3Scale(dir, 30));
    c.target.y = onRoad(s + 30, 1.1f).y;
    c.fovy = kCockpitFov;
  } else {
    // A few bike lengths back, a little above the rider's head, looking
    // just past them so the road ahead is in view.
    float back = std::clamp(6.5f * zoom, 3.0f, 25.0f);
    c.eye = onRoad(s - back, 1.0f + back * 0.3f);
    if (ground) c.eye.y = std::max(c.eye.y, ground(c.eye.x, c.eye.z) + 1.0f);
    c.target = onRoad(s + 6, 1.1f);
    c.fovy = kChaseFov;
  }
  return c;
}

void RoadRig::follow(const CamShot& want, CamMode m, float dt) {
  if (!snapped) {
    shot = want;
    snapped = true;
    return;
  }
  // First person is the rider's head: it goes where the bike goes.
  float eyeRate = 1 - std::exp(-dt * 6.0f);
  float lookRate = 1 - std::exp(-dt * (m == CamMode::Cockpit ? 5.0f : 4.0f));
  if (m == CamMode::Cockpit) {
    // Turn the head, not chase a point: ease the direction it looks in.
    // (Easing the point itself lags behind the bike, and round a tight
    // bend swings the view across.)
    Vector3 look = Vector3Lerp(Vector3Subtract(shot.target, shot.eye), Vector3Subtract(want.target, want.eye), lookRate);
    shot.eye = want.eye;
    shot.target = Vector3Add(want.eye, look);
  } else {
    shot.eye = Vector3Lerp(shot.eye, want.eye, eyeRate);
    shot.target = Vector3Lerp(shot.target, want.target, lookRate);
  }
  shot.fovy = want.fovy;
}

float lodDistanceFor(float fovy) {
  // On-screen size goes as 1 / (distance * tan(fov / 2)).
  float d = kLodDistance * std::tan(kDioramaFov / 2 * DEG2RAD) / std::tan(fovy / 2 * DEG2RAD);
  return std::clamp(d, kLodMin, kLodDistance);
}

DepthRange dioramaDepth(float dist) {
  // The near plane moves out with the camera, which keeps the depth buffer
  // fine enough for the land and water many kilometres off.
  DepthRange d;
  d.nearPlane = std::clamp(dist * 0.03f, 1.0f, 400.0f);
  d.farPlane = 60000;
  d.fogStart = dist * 1.1f;
  d.fogEnd = dist * 4.0f + 600;
  return d;
}

DepthRange roadDepth(CamMode m) {
  // Near enough for the road under the wheels (first person looks over
  // the bars); far enough for the land to the horizon, and no further, so
  // a 24-bit depth buffer still tells a lake from its shore 2 km off.
  DepthRange d;
  d.nearPlane = m == CamMode::Cockpit ? 0.3f : 0.5f;
  d.farPlane = 30000;
  d.fogStart = 400;
  d.fogEnd = 3200;
  return d;
}

DepthRange lerpDepth(const DepthRange& a, const DepthRange& b, float t) {
  // The planes in log space: a straight blend from 400 m to 0.3 m would
  // sit near 400 m most of the way.
  auto lg = [&](float x, float y) { return std::exp(Lerp(std::log(x), std::log(y), t)); };
  return {lg(a.nearPlane, b.nearPlane), lg(a.farPlane, b.farPlane), Lerp(a.fogStart, b.fogStart, t),
          Lerp(a.fogEnd, b.fogEnd, t)};
}
