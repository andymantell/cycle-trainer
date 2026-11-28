// Frame rendering: the sun's shadow map, the lit scene into an off-screen
// target, then the tilt-shift lens and grade onto the screen.
#pragma once
#include <functional>

#include "raylib.h"

struct Light {
  Vector3 sunDir = {-0.55f, 0.62f, -0.56f};  // towards the sun: low, from the front left
  Vector3 sunColor = {1.55f, 1.32f, 1.05f};
  Vector3 skyColor = {0.42f, 0.52f, 0.68f};
  Vector3 groundColor = {0.30f, 0.26f, 0.20f};
  Color skyTop = {118, 170, 222, 255}, skyHorizon = {226, 236, 238, 255};
};

struct Lens {
  float focusY = 0.5f;    // screen height of the sharp band, 0 top .. 1 bottom
  float bandHalf = 0.07f;
  float maxRadius = 9.0f;  // pixels at 1080p
};

class Renderer {
 public:
  void init(int width, int height);
  void unload();
  // draw(material) draws everything; it's called for the shadow pass and the scene pass.
  void frame(const Camera3D& cam, Vector3 shadowCentre, float shadowExtent, const Light& light, const Lens& lens,
             const std::function<void(Material&)>& draw);

  Material world{};

 private:
  int w_ = 0, h_ = 0;
  Shader worldShader_{}, depthShader_{}, tilt_{};
  Material depth_{};
  RenderTexture2D shadow_{}, scene_{}, blur_{};
  int shadowSize_ = 2048;
  int locLightVP_ = -1, locSunDir_, locSunColor_, locSky_, locGround_, locFog_, locFogStart_, locFogEnd_, locCam_,
      locShadowTexel_, locShadowMap_;
  int locRes_, locDir_, locFocus_, locBand_, locRadius_, locGrade_;
};
