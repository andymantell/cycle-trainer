#version 330
// Every lit thing in the world: position and a colour per vertex. Normals
// come from the screen-space derivatives in the fragment shader, which is
// what gives the flat, faceted low-poly look; the land with smooth shading
// on brings a normal per vertex instead (and `smoothShade` says to use it). A vertex's alpha below 255
// says how much the wind sways it (tree tops, bushes).
in vec3 vertexPosition;
in vec4 vertexColor;
in vec3 vertexNormal;

uniform mat4 mvp;
uniform mat4 matModel;
uniform mat4 matView;
uniform mat4 matProjection;
uniform mat4 lightVP;
uniform float time;

out vec3 fragWorld;
out vec4 fragColor;
out vec4 fragLight;
out vec3 fragNormal;

void main() {
  vec4 world = matModel * vec4(vertexPosition, 1.0);
  float sway = 1.0 - vertexColor.a;
  world.xz += sway * 0.22 * vec2(sin(time * 1.5 + world.x * 0.31 + world.z * 0.17),
                                 cos(time * 1.2 + world.z * 0.27 + world.x * 0.11));
  fragWorld = world.xyz;
  fragColor = vertexColor;
  fragLight = lightVP * world;
  fragNormal = mat3(matModel) * vertexNormal;
  gl_Position = matProjection * matView * world;
}
