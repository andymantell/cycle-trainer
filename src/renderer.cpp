#include "renderer.h"

#include <string>

#include "raymath.h"
#include "rlgl.h"

namespace {
const double kShadowFar = 1400.0;
std::string shaderPath(const char* name) { return std::string(TRAINER_ROOT) + "/shaders/" + name; }

RenderTexture2D loadShadowTarget(int size) {
  RenderTexture2D t{};
  t.id = rlLoadFramebuffer();
  rlEnableFramebuffer(t.id);
  // A small colour attachment as well as the depth, for drivers that won't
  // complete a depth-only framebuffer.
  t.texture.id = rlLoadTexture(nullptr, size, size, PIXELFORMAT_UNCOMPRESSED_GRAYSCALE, 1);
  t.texture.width = size;
  t.texture.height = size;
  t.texture.format = PIXELFORMAT_UNCOMPRESSED_GRAYSCALE;
  t.texture.mipmaps = 1;
  t.depth.id = rlLoadTextureDepth(size, size, false);
  t.depth.width = size;
  t.depth.height = size;
  t.depth.format = 19;  // DEPTH_COMPONENT_24BIT
  t.depth.mipmaps = 1;
  rlFramebufferAttach(t.id, t.texture.id, RL_ATTACHMENT_COLOR_CHANNEL0, RL_ATTACHMENT_TEXTURE2D, 0);
  rlFramebufferAttach(t.id, t.depth.id, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
  if (!rlFramebufferComplete(t.id)) TraceLog(LOG_WARNING, "shadow framebuffer is not complete");
  rlDisableFramebuffer();
  return t;
}

void set3(Shader s, int loc, Vector3 v) { SetShaderValue(s, loc, &v, SHADER_UNIFORM_VEC3); }
void set1(Shader s, int loc, float v) { SetShaderValue(s, loc, &v, SHADER_UNIFORM_FLOAT); }
Vector3 rgb(Color c) { return {c.r / 255.0f, c.g / 255.0f, c.b / 255.0f}; }
}  // namespace

void Renderer::init(int width, int height) {
  w_ = width;
  h_ = height;
  worldShader_ = LoadShader(shaderPath("world.vs").c_str(), shaderPath("world.fs").c_str());
  worldShader_.locs[SHADER_LOC_MATRIX_MODEL] = GetShaderLocation(worldShader_, "matModel");
  locLightVP_ = GetShaderLocation(worldShader_, "lightVP");
  locSunDir_ = GetShaderLocation(worldShader_, "sunDir");
  locSunColor_ = GetShaderLocation(worldShader_, "sunColor");
  locSky_ = GetShaderLocation(worldShader_, "skyColor");
  locGround_ = GetShaderLocation(worldShader_, "groundColor");
  locFog_ = GetShaderLocation(worldShader_, "fogColor");
  locFogStart_ = GetShaderLocation(worldShader_, "fogStart");
  locFogEnd_ = GetShaderLocation(worldShader_, "fogEnd");
  locCam_ = GetShaderLocation(worldShader_, "camPos");
  locShadowTexel_ = GetShaderLocation(worldShader_, "shadowTexel");
  locShadowMap_ = GetShaderLocation(worldShader_, "shadowMap");
  depthShader_ = LoadShader(shaderPath("depth.vs").c_str(), shaderPath("depth.fs").c_str());
  tilt_ = LoadShader(nullptr, shaderPath("tiltshift.fs").c_str());
  locRes_ = GetShaderLocation(tilt_, "resolution");
  locDir_ = GetShaderLocation(tilt_, "direction");
  locFocus_ = GetShaderLocation(tilt_, "focusY");
  locBand_ = GetShaderLocation(tilt_, "bandHalf");
  locRadius_ = GetShaderLocation(tilt_, "maxRadius");
  locGrade_ = GetShaderLocation(tilt_, "grade");

  world = LoadMaterialDefault();
  world.shader = worldShader_;
  depth_ = LoadMaterialDefault();
  depth_.shader = depthShader_;

  shadow_ = loadShadowTarget(shadowSize_);
  scene_ = LoadRenderTexture(w_, h_);
  blur_ = LoadRenderTexture(w_, h_);
  SetTextureFilter(scene_.texture, TEXTURE_FILTER_BILINEAR);
  SetTextureFilter(blur_.texture, TEXTURE_FILTER_BILINEAR);
  int slot = 10;
  SetShaderValue(worldShader_, locShadowMap_, &slot, SHADER_UNIFORM_INT);
}

void Renderer::unload() {
  UnloadRenderTexture(scene_);
  UnloadRenderTexture(blur_);
  rlUnloadFramebuffer(shadow_.id);
  rlUnloadTexture(shadow_.texture.id);
  rlUnloadTexture(shadow_.depth.id);
  UnloadShader(worldShader_);
  UnloadShader(depthShader_);
  UnloadShader(tilt_);
}

void Renderer::frame(const Camera3D& cam, Vector3 centre, float extent, const Light& light, const Lens& lens,
                     const std::function<void(Material&)>& draw) {
  rlDisableBackfaceCulling();

  // 1. Shadow map, from an orthographic camera looking down the sun.
  Camera3D sun{};
  Vector3 dir = Vector3Normalize(light.sunDir);
  sun.target = centre;
  sun.position = Vector3Add(centre, Vector3Scale(dir, 600));
  sun.up = {0, 1, 0};
  sun.fovy = extent;
  sun.projection = CAMERA_ORTHOGRAPHIC;
  Matrix lightVP;
  BeginTextureMode(shadow_);
  ClearBackground(WHITE);
  rlSetClipPlanes(1.0, kShadowFar);
  BeginMode3D(sun);
  lightVP = MatrixMultiply(rlGetMatrixModelview(), rlGetMatrixProjection());
  draw(depth_);
  EndMode3D();
  EndTextureMode();
  rlSetClipPlanes(1.0, 8000.0);

  // 2. The lit scene.
  SetShaderValueMatrix(worldShader_, locLightVP_, lightVP);
  set3(worldShader_, locSunDir_, dir);
  set3(worldShader_, locSunColor_, light.sunColor);
  set3(worldShader_, locSky_, light.skyColor);
  set3(worldShader_, locGround_, light.groundColor);
  set3(worldShader_, locFog_, rgb(light.skyHorizon));
  float dist = Vector3Distance(cam.position, cam.target);
  set1(worldShader_, locFogStart_, dist * 1.1f);
  set1(worldShader_, locFogEnd_, dist * 4.0f + 600);
  set3(worldShader_, locCam_, cam.position);
  set1(worldShader_, locShadowTexel_, 1.0f / float(shadowSize_));
  // Bias in depth units: about 8 cm, plus more on faces turned from the sun.
  set1(worldShader_, GetShaderLocation(worldShader_, "biasUnit"), 1.0f / float(kShadowFar));

  BeginTextureMode(scene_);
  ClearBackground(light.skyHorizon);
  DrawRectangleGradientV(0, 0, w_, h_, light.skyTop, light.skyHorizon);
  BeginMode3D(cam);
  rlActiveTextureSlot(10);
  rlEnableTexture(shadow_.depth.id);
  rlActiveTextureSlot(0);
  draw(world);
  rlActiveTextureSlot(10);
  rlDisableTexture();
  rlActiveTextureSlot(0);
  EndMode3D();
  EndTextureMode();

  // 3. Tilt-shift: blur across into blur_, then down onto the screen.
  Vector2 res{float(w_), float(h_)};
  float focus = 1.0f - lens.focusY;  // render textures are upside down
  float radius = lens.maxRadius * float(h_) / 1080.0f;
  SetShaderValue(tilt_, locRes_, &res, SHADER_UNIFORM_VEC2);
  SetShaderValue(tilt_, locFocus_, &focus, SHADER_UNIFORM_FLOAT);
  SetShaderValue(tilt_, locBand_, &lens.bandHalf, SHADER_UNIFORM_FLOAT);
  SetShaderValue(tilt_, locRadius_, &radius, SHADER_UNIFORM_FLOAT);
  Rectangle src{0, 0, float(w_), -float(h_)};
  BeginTextureMode(blur_);
  BeginShaderMode(tilt_);
  Vector2 across{1, 0};
  int grade = 0;
  SetShaderValue(tilt_, locDir_, &across, SHADER_UNIFORM_VEC2);
  SetShaderValue(tilt_, locGrade_, &grade, SHADER_UNIFORM_INT);
  DrawTextureRec(scene_.texture, src, {0, 0}, WHITE);
  EndShaderMode();
  EndTextureMode();

  BeginShaderMode(tilt_);
  Vector2 down{0, 1};
  grade = 1;
  SetShaderValue(tilt_, locDir_, &down, SHADER_UNIFORM_VEC2);
  SetShaderValue(tilt_, locGrade_, &grade, SHADER_UNIFORM_INT);
  DrawTextureRec(blur_.texture, src, {0, 0}, WHITE);
  EndShaderMode();
}
