// Frame rendering: the sun's shadow map, the lit scene into an off-screen
// target, a half-resolution blur, then the tilt-shift composite with FXAA
// and the grade onto the screen.
#pragma once
#include <functional>
#include <string>

#include "camera.h"
#include "msaa.h"
#include "raylib.h"

struct Light {
  Vector3 sunDir = {-0.55f, 0.62f, -0.56f};  // towards the sun: low, from the front left
  Vector3 sunColor = {1.55f, 1.32f, 1.05f};
  Vector3 skyColor = {0.42f, 0.52f, 0.68f};
  Vector3 groundColor = {0.30f, 0.26f, 0.20f};
  Color skyTop = {118, 170, 222, 255}, skyHorizon = {226, 236, 238, 255};
  float haze = 1;  // how thick the air is: 2 brings the distance haze in to half as far
  float glow = 0;  // night: this much of their own light from the brightest colours (signs, windows, lamps, road paint)
};

struct Lens {
  float focusY = 0.5f;  // screen height of the sharp band, 0 top .. 1 bottom
  float bandHalf = 0.07f;
  float radius = 7.0f;  // blur radius in pixels at 1080p
  float fade = 0;       // white-out for stage changes
  // The clip planes and haze; fogEnd 0 takes them from how far the camera
  // is from its target (the diorama's, see dioramaDepth).
  DepthRange depth{1, 60000, 0, 0};
};

enum class Pass { Shadow, Scene };

class Renderer {
 public:
  // shadowMap: the shadow map's size; scale: the 3D picture's resolution,
  // of the screen's; msaa: antialiasing samples, 0 for none (see
  // GraphicsPreset; a card that can't multisample just goes without). False if this graphics driver
  // wouldn't take a shader or a render target: the game can't draw then,
  // and should say so and stop rather than run with a broken picture.
  bool init(int width, int height, int shadowMap = 2048, float scale = 1, int msaa = 0);
  // What init() couldn't set up, for the log.
  const std::string& problem() const { return problem_; }
  void unload();
  void resize(int width, int height);
  // A new render quality's shadow map size, resolution and antialiasing;
  // false (and the old shadow map kept) if the driver won't make the new one.
  bool setQuality(int shadowMap, float scale, int msaa);
  // The antialiasing samples in use: 0 for none (FXAA only).
  int msaaSamples() const { return msaa_.samples(); }
  // draw(material, pass) draws everything, once per pass.
  void frame(const Camera3D& cam, Vector3 shadowCentre, float shadowExtent, const Light& light, const Lens& lens,
             float time, const std::function<void(Material&, Pass)>& draw);
  void setWater(bool on);  // around the lake draws, in the scene pass
  void setSmooth(bool on);  // around the draws of land with a normal per vertex (Terrain::smooth), in the scene pass
  void setGhost(float alpha);  // around the ghost rider's draws, in the scene pass: 0 off
  // Keep the line of sight to `at` clear of trees for `radius` metres round
  // it (the diorama camera over singletrack in the woods); 0 for no such thing.
  void setPeek(Vector3 at, float radius);
  // The haze that hides where the land stops: everything is lost in it by
  // `end` metres (across the ground) from `centre`, starting at `start`.
  void setHorizon(Vector2 centre, float start, float end);

  Material world{};

 private:
  int w_ = 0, h_ = 0;            // the 3D picture's size
  int screenW_ = 0, screenH_ = 0;
  float scale_ = 1;
  int msaaWanted_ = 0;
  MsaaTarget msaa_;
  std::string problem_;
  Shader worldShader_{}, depthShader_{}, blur_{}, comp_{};
  Material depth_{};
  RenderTexture2D shadow_{}, scene_{}, halfA_{}, halfB_{};
  int shadowSize_ = 2048;
  int locLightVP_ = -1, locSunDir_, locSunColor_, locSky_, locGround_, locFog_, locFogStart_, locFogEnd_, locCam_,
      locShadowTexel_, locGlow_, locBias_, locWater_, locSmooth_, locGhost_, locPeek_, locTime_, locDepthTime_, locHorizon_;
  int locStep_, locTexel_, locFocus_, locBand_, locFade_, locBlurTex_;
};
