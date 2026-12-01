#include "stage_draw.h"

#include <algorithm>
#include <cmath>

#include "raymath.h"
#include "results.h"
#include "rlgl.h"
#include "scenery.h"
#include "terrain.h"

long gDrawn[2] = {0, 0};

BlockView blockOf(const Stage& st) {
  const Terrain& t = *st.terrain;
  return {{(t.minX + t.maxX) / 2, (t.baseY + t.peakY) / 2, (t.minZ + t.maxZ) / 2},
          std::max(t.maxX - t.minX, t.maxZ - t.minZ)};
}

void drawStage(Stage& st, Renderer& r, Material& mat, Pass pass, const Camera3D& cam, float viewRadius, float clock,
               const Rider* rider, const Ride* ride, Matrix bike, const std::string& lod, const ViewTuning& tune,
               const GhostDraw& ghost) {
  // A tile is drawn if it is near enough and some of it is inside this
  // pass's view (the camera's, or the box the sun's shadow map covers);
  // close to the camera in full, further off as its far stand-ins.
  TileView v;
  v.viewProj = MatrixMultiply(rlGetMatrixModelview(), rlGetMatrixProjection());
  v.camViewProj = viewProjOf(cam, float(GetScreenWidth()) / float(GetScreenHeight()));
  v.shadow = pass == Pass::Shadow;
  v.target = cam.target;
  v.viewRadius = viewRadius;
  v.eye = cam.position;
  v.lodDistance = tune.lodDistance;
  v.sceneryReach = tune.sceneryReach;
  v.farShadow = tune.farShadow;
  v.forceFar = lod == "far";
  v.forceNear = lod == "near";
  auto draw = [&](const std::vector<Tile>& tiles, bool scenery) {
    for (auto& tile : tiles)
      if (const Mesh* m = tileMesh(tile, v, scenery)) {
        gDrawn[pass == Pass::Scene] += m->triangleCount;
        DrawMesh(*m, mat, MatrixIdentity());
      }
  };
  // Land built smooth brings its own normals; the shader is told while it draws.
  const bool smoothLand = pass == Pass::Scene && st.terrain->smooth;
  if (smoothLand) r.setSmooth(true);
  draw(st.terrain->tiles, false);
  if (pass == Pass::Scene) {
    // The land out to the horizon: only in view of the camera (no shadows
    // out there), however far away.
    for (auto& tile : st.terrain->skirt)
      if (boxInView(tile.box, v.viewProj, 2.0f)) {
        gDrawn[1] += tile.mesh.triangleCount;
        DrawMesh(tile.mesh, mat, MatrixIdentity());
      }
  }
  if (smoothLand) r.setSmooth(false);
  draw(st.scenery.tiles, true);
  if (pass == Pass::Scene) {
    r.setWater(!st.terrain->frozen);  // ice doesn't ripple
    DrawMesh(st.terrain->water, mat, MatrixIdentity());
    r.setWater(false);
  }
  const Terrain& t = *st.terrain;
  for (auto& cl : st.scenery.cloudList) {
    float span = t.maxX - t.minX;
    float x = t.minX + std::fmod(cl.pos.x - t.minX + clock * cl.speed + span * 10, span);
    Matrix m = MatrixMultiply(MatrixMultiply(MatrixScale(cl.scale, cl.scale * 0.8f, cl.scale), MatrixRotateY(cl.yaw)),
                              MatrixTranslate(x, cl.pos.y, cl.pos.z));
    DrawMesh(st.scenery.clouds[cl.kind], mat, m);
  }
  // First person: the rider's shadow on the road, but not the rider (the
  // camera is in their head).
  if (rider && ride && (pass == Pass::Shadow || tune.drawRider)) rider->draw(mat, bike, *ride);
  // The ghost last, see-through over everything else, and casting no shadow.
  if (ghost.on && ghost.rider && pass == Pass::Scene) {
    r.setGhost(0.42f);
    ghost.rider->draw(mat, ghost.bike, ghost.ride);
    r.setGhost(0);
  }
}

void drawGhostChip(const Hud& hud, const GhostTrace& g, const Ride& ride, const Course& c, float stageStart, float top) {
  const float k = hudK(), W = float(GetScreenWidth()), H = float(GetScreenHeight());
  float gs = g.distanceAt(ride.time) - stageStart;
  if (ride.time < g.seconds() && gs >= 0 && gs <= c.length && !c.height.empty()) {
    Rectangle pr = hudProfileRect(W, H);
    float lo = *std::min_element(c.height.begin(), c.height.end()), hi = std::max(lo + 30, c.top());
    float base = pr.y + pr.height - 10 * k, span = pr.height - 34 * k;
    Vector2 at{pr.x + pr.width * gs / c.length, base - (c.heightAt(gs) - lo) / (hi - lo) * span};
    DrawCircleV(at, 9 * k, WHITE);
    DrawCircleV(at, 6.5f * k, Color{150, 205, 245, 255});
  }
  bool ok = false;
  float ahead = aheadBy(g, ride.distance, ride.time, &ok);
  std::string text;
  Color col = kSoft;
  if (!ok) {
    // Past the end of the ghost's ride: it finished, or it hasn't got this far yet.
    text = ride.time >= g.seconds() ? "Ghost finished in " + clockText(g.seconds()) : "Your ghost hasn't got here yet";
  } else if (std::fabs(ahead) < 1) {
    text = "Level with your ghost";
    col = kInk;
  } else {
    text = clockText(std::fabs(ahead)) + (ahead > 0 ? " ahead of your ghost" : " behind your ghost");
    col = ahead > 0 ? Color{40, 140, 70, 255} : Color{200, 60, 50, 255};
  }
  // Under the ride totals, or under the heart rate panel (whose height
  // depends on whether a zone is showing) when there is one.
  Rectangle r{28 * k, top > 0 ? top + 14 * k : 266 * k, 420 * k, 48 * k};
  hud.panel(r);
  DrawCircleV({r.x + 30 * k, r.y + r.height / 2}, 11 * k, Color{150, 205, 245, 255});
  hud.text(text, r.x + 54 * k, r.y + 10 * k, 26 * k, col);
}
