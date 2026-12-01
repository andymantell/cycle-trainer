// Where the camera is, and drawing the world (see game.h).
#include "game.h"

#include <cmath>

#include "biome.h"

// Camera: behind the title rider in the menus; the rider when riding.
void Game::placeCamera() {
  view = state == State::Riding ? stage.get() : (backdrop && backdrop->uploaded ? backdrop.get() : nullptr);
  bike = MatrixIdentity();
  riderPos = {};
  blend = 0;
  if (view && titleShowing()) {
    // The ride behind the menus, from the chase camera (see game_title.cpp).
    bike = titleModel.pose(view->road, view->course, titleRider.ride);
    riderPos = {bike.m12, bike.m13, bike.m14};
    titleRig.follow(roadShot(CamMode::Chase, view->road, titleRider.ride.s, riderPos, 1,
                             [&](float x, float z) { return view->terrain->heightAt(x, z); }),
                    CamMode::Chase, shotMode ? 10.0f : dt);
    cam.position = titleRig.shot.eye;
    cam.target = titleRig.shot.target;
    cam.fovy = titleRig.shot.fovy;
    lens.depth = roadDepth(CamMode::Chase);
    lens.depth.fogEnd = gfx.roadFogEnd;
    lens.focusY = 0.6f;
    lens.bandHalf = 1.2f;  // no tilt-shift from the road
    lens.radius = 0;
    lens.fade = titleFade >= 0 ? smoothstep(0.0f, 1.0f, 1 - std::fabs(titleFade * 2 - 1)) : 0.0f;
    blend = 1;
  } else if (view) {
    BlockView bv = blockOf(*view);
    Vector3 target = bv.centre;
    float far = bv.size * 2.5f;
    float dist = far, yaw = 25 + clock * 3, pitch = 40;
    if (state == State::Riding) {
      bike = rider.pose(stage->road, stage->course, ride);
      riderPos = {bike.m12, bike.m13, bike.m14};
      // The ghost, where it was at this time on its ride: drawn only on
      // this stage, within sight, and until it finishes.
      ghostDraw.on = false;
      if (ghostLoaded && !ghost.empty() && ride.time < ghost.seconds()) {
        float gs = ghost.distanceAt(ride.time) - stageStart;
        if (gs >= 0 && gs < stage->road.last() - 20 && std::fabs(gs - ride.s) < 400) {
          Ride& g = ghostDraw.ride;
          g.s = gs;
          g.v = ghost.speedAt(ride.time);
          if (!paused && !confirmEnd) ghostCrank += dt * (g.v > 0.5f ? 85.0f / 60.0f * 2 * PI : 0);
          g.crank = ghostCrank;
          g.wheel = gs / 0.34f;
          ghostDraw.rider = &ghostRider;
          ghostDraw.bike = ghostRider.pose(stage->road, stage->course, g);
          ghostDraw.on = true;
        }
      }
      rig.follow(*stage, riderPos, ride.s, (frames == 0 || shotMode) ? 10.0f : dt);
      blend = overview ? 0.0f : smoothstep(0.0f, 1.0f, intro);
      if (trans >= 0) blend *= smoothstep(0.0f, 1.0f, std::fabs(trans - 0.5f) * 2);
      target = Vector3Lerp(bv.centre, rig.target, blend);
      dist = far + (100 * zoom - far) * blend;
      yaw = 25 + wrapDeg(rig.yaw - 25) * blend;
      pitch = 36 + 6 * (1 - blend);
    }
    cam.target = target;
    cam.position = Vector3Add(target, cameraOffset(dist, yaw, pitch));
    cam.fovy = kDioramaFov;
    lens.depth = DepthRange{1, 60000, 0, 0};  // the diorama's, from the camera's distance
    bool road = state == State::Riding && onTheRoad(camMode);
    if (road) {
      // Chase or first person: from the whole block (the overview, the
      // fly-in, a stage change) down to the road.
      roadRig.follow(roadShot(camMode, stage->road, ride.s, riderPos, zoom,
                              [&](float x, float z) { return stage->terrain->heightAt(x, z); }),
                     camMode, (frames == 0 || shotMode) ? 10.0f : dt);
      Vector3 overEye = Vector3Add(bv.centre, cameraOffset(far, 25, 42));
      cam.position = Vector3Lerp(overEye, roadRig.shot.eye, blend);
      cam.target = Vector3Lerp(bv.centre, roadRig.shot.target, blend);
      cam.fovy = Lerp(kDioramaFov, roadRig.shot.fovy, blend);
      DepthRange rd = roadDepth(camMode);
      rd.fogEnd = gfx.roadFogEnd;
      lens.depth = lerpDepth(dioramaDepth(Vector3Distance(cam.position, cam.target)), rd, blend);
    }
    int sw = GetScreenWidth(), sh = GetScreenHeight();
    Vector2 sp = state == State::Riding ? GetWorldToScreenEx(riderPos, cam, sw, sh) : Vector2{0, sh * 0.55f};
    lens.focusY = Clamp(Lerp(0.55f, sp.y / float(sh), blend), 0.15f, 0.85f);
    // No tilt-shift from the road: the lens opens out to nothing.
    lens.bandHalf = Lerp(0.16f, road ? 1.2f : 0.06f, blend);
    lens.radius = Lerp(7.0f, road ? 0.0f : 9.0f, blend);
    lens.fade = trans >= 0 ? smoothstep(0.3f, 0.5f, 0.5f - std::fabs(trans - 0.5f)) : 0.0f;
  }

  if (view) {
    light = biome(view->course.biome).light;
    const Terrain& t = *view->terrain;
    renderer.setHorizon({t.centreX, t.centreZ}, t.horizonStart, t.horizonEnd);
  }
}

void Game::drawWorld() {
  ClearBackground(light.skyTop);
  if (view) {
    float viewRadius = Vector3Distance(cam.position, cam.target) * 0.55f + 120;
    float shadowExtent = Lerp(blockOf(*view).size * 1.4f, 180.0f * zoom, blend);
    Vector3 shadowCentre = cam.target;
    bool title = titleShowing();
    bool withRider = state == State::Riding;
    ViewTuning tune;
    tune.lodDistance = kLodDistance * gfx.lodScale;
    tune.farShadow = gfx.farShadowDistance;
    if (title || (withRider && onTheRoad(camMode))) {
      // From the road the camera sees to the horizon: the land all the
      // way (no view radius), the scenery to where the haze has it, full
      // detail only as far as a wide lens needs it, and shadows round
      // the road ahead.
      viewRadius = 1e9f;
      tune.lodDistance = lodDistanceFor(cam.fovy) * gfx.lodScale;
      tune.sceneryReach = Lerp(1e9f, gfx.roadSceneryReach, blend);
      tune.drawRider = title || !(camMode == CamMode::Cockpit && blend > 0.9f);
      Vector3 fwd = Vector3Subtract(cam.target, cam.position);
      fwd.y = 0;
      Vector3 ahead = Vector3Add(cam.position, Vector3Scale(Vector3Normalize(fwd), 70));
      shadowCentre = Vector3Lerp(cam.target, ahead, blend);
      shadowExtent = Lerp(blockOf(*view).size * 1.4f, 220.0f, blend);
    }
    // The diorama looks down through the trees that crowd a trail: keep
    // its view of the rider clear (see world.fs). Not on a road, where the
    // trees stand back; nor from the trail itself.
    bool peek = withRider && !onTheRoad(camMode) && view->course.bike == Bike::Mtb;
    renderer.setPeek(Vector3Add(riderPos, {0, 0.9f, 0}), peek ? kPeekRadius * smoothstep(0.6f, 1.0f, blend) : 0.0f);
    renderer.frame(cam, shadowCentre, shadowExtent, light, lens, clock, [&](Material& m, Pass pass) {
      const Rider* who = withRider ? &rider : title ? &titleModel : nullptr;
      const Ride* how = withRider ? &ride : title ? &titleRider.ride : nullptr;
      drawStage(*view, renderer, m, pass, cam, blend > 0.98f ? viewRadius : 1e9f, clock, who, how, bike, args.lod,
                tune, withRider ? ghostDraw : GhostDraw{});
    });
  } else {
    DrawRectangleGradientV(0, 0, GetScreenWidth(), GetScreenHeight(), light.skyTop, light.skyHorizon);
  }
}
