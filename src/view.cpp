#include "view.h"

#include <algorithm>
#include <cmath>

#include "raymath.h"

Matrix viewProjOf(const Camera3D& cam, float aspect, double nearPlane, double farPlane) {
  Matrix view = MatrixLookAt(cam.position, cam.target, cam.up), proj;
  if (cam.projection == CAMERA_ORTHOGRAPHIC) {
    double top = cam.fovy / 2.0, right = top * aspect;
    proj = MatrixOrtho(-right, right, -top, top, nearPlane, farPlane);
  } else {
    proj = MatrixPerspective(cam.fovy * DEG2RAD, aspect, nearPlane, farPlane);
  }
  return MatrixMultiply(view, proj);
}

float distanceTo(const BoundingBox& b, Vector3 p) {
  Vector3 q{std::clamp(p.x, b.min.x, b.max.x), std::clamp(p.y, b.min.y, b.max.y), std::clamp(p.z, b.min.z, b.max.z)};
  return Vector3Distance(p, q);
}

const Mesh* tileMesh(const Tile& t, const TileView& v, bool scenery) {
  Vector3 c = Vector3Scale(Vector3Add(t.box.min, t.box.max), 0.5f);
  float half = std::max(t.box.max.x - t.box.min.x, t.box.max.z - t.box.min.z) / 2;
  if (Vector2Distance({c.x, c.z}, {v.target.x, v.target.z}) >= v.viewRadius + half) return nullptr;
  if (v.shadow && scenery && !boxInView(t.box, v.camViewProj, kShadowReach)) return nullptr;
  // The pad is for what the wind sways and for the edge of the shadow blur.
  if (!boxInView(t.box, v.viewProj, 2.0f)) return nullptr;
  float d = distanceTo(t.box, v.eye);
  if (scenery && d > v.sceneryReach) return nullptr;
  bool close = v.forceNear || (!v.forceFar && d < v.lodDistance);
  if (v.shadow && scenery && !close && d > kFarShadowDistance) return nullptr;
  return t.pick(close);
}

long drawnVertices(const std::vector<Tile>& tiles, const TileView& v, bool scenery) {
  long n = 0;
  for (auto& t : tiles)
    if (const Mesh* m = tileMesh(t, v, scenery)) n += m->vertexCount;
  return n;
}
