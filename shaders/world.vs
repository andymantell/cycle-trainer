#version 330
// Every lit thing in the world: position and a colour per vertex. Normals
// come from the screen-space derivatives in the fragment shader, which is
// what gives the flat, faceted low-poly look.
in vec3 vertexPosition;
in vec4 vertexColor;

uniform mat4 mvp;
uniform mat4 matModel;
uniform mat4 lightVP;

out vec3 fragWorld;
out vec4 fragColor;
out vec4 fragLight;

void main() {
  vec4 world = matModel * vec4(vertexPosition, 1.0);
  fragWorld = world.xyz;
  fragColor = vertexColor;
  fragLight = lightVP * world;
  gl_Position = mvp * vec4(vertexPosition, 1.0);
}
