#version 330
// The finished frame: the sharp image (FXAA'd, since the scene target has
// no multisampling) blended into the blurred one away from the tilt-shift
// band, then the grade: a little saturation, contrast and a vignette.
in vec2 fragTexCoord;
uniform sampler2D texture0;  // sharp scene
uniform sampler2D blurTex;   // half-resolution blur
uniform vec2 texel;          // 1 / full resolution
uniform float focusY;        // texture coordinates, 0 bottom .. 1 top
uniform float bandHalf;
uniform float fade;          // 0 normal .. 1 white, for stage changes
out vec4 finalColor;

vec3 fxaa(vec2 uv) {
  const vec3 L = vec3(0.299, 0.587, 0.114);
  vec3 nw = texture(texture0, uv + vec2(-1.0, -1.0) * texel).rgb;
  vec3 ne = texture(texture0, uv + vec2(1.0, -1.0) * texel).rgb;
  vec3 sw = texture(texture0, uv + vec2(-1.0, 1.0) * texel).rgb;
  vec3 se = texture(texture0, uv + vec2(1.0, 1.0) * texel).rgb;
  vec3 m = texture(texture0, uv).rgb;
  float lnw = dot(nw, L), lne = dot(ne, L), lsw = dot(sw, L), lse = dot(se, L), lm = dot(m, L);
  float lmin = min(lm, min(min(lnw, lne), min(lsw, lse)));
  float lmax = max(lm, max(max(lnw, lne), max(lsw, lse)));
  if (lmax - lmin < 0.04) return m;
  vec2 dir = vec2(-((lnw + lne) - (lsw + lse)), (lnw + lsw) - (lne + lse));
  float reduce = max((lnw + lne + lsw + lse) * 0.03125, 1.0 / 128.0);
  float rcp = 1.0 / (min(abs(dir.x), abs(dir.y)) + reduce);
  dir = clamp(dir * rcp, -8.0, 8.0) * texel;
  vec3 a = 0.5 * (texture(texture0, uv + dir * (1.0 / 3.0 - 0.5)).rgb + texture(texture0, uv + dir * (2.0 / 3.0 - 0.5)).rgb);
  vec3 b = a * 0.5 + 0.25 * (texture(texture0, uv - dir * 0.5).rgb + texture(texture0, uv + dir * 0.5).rgb);
  float lb = dot(b, L);
  return (lb < lmin || lb > lmax) ? a : b;
}

void main() {
  vec2 uv = fragTexCoord;
  float amount = smoothstep(bandHalf, bandHalf + 0.3, abs(uv.y - focusY));
  vec3 col = amount < 0.98 ? fxaa(uv) : vec3(0.0);
  col = mix(col, texture(blurTex, uv).rgb, amount);
  float l = dot(col, vec3(0.299, 0.587, 0.114));
  col = mix(vec3(l), col, 1.08);
  col = (col - 0.5) * 1.05 + 0.5;
  vec2 v = uv - 0.5;
  col *= 1.0 - dot(v, v) * 0.55;
  col = mix(col, vec3(0.97, 0.98, 1.0), fade);
  finalColor = vec4(clamp(col, 0.0, 1.0), 1.0);
}
