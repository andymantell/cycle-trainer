#version 330
// Shadow-map pass: the same sway as world.vs, so shadows move with the trees.
in vec3 vertexPosition;
in vec4 vertexColor;
uniform mat4 matModel;
uniform mat4 matView;
uniform mat4 matProjection;
uniform float time;
void main() {
  vec4 world = matModel * vec4(vertexPosition, 1.0);
  float sway = 1.0 - vertexColor.a;
  world.xz += sway * 0.22 * vec2(sin(time * 1.5 + world.x * 0.31 + world.z * 0.17),
                                 cos(time * 1.2 + world.z * 0.27 + world.x * 0.11));
  gl_Position = matProjection * matView * world;
}
