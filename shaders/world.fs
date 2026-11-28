#version 330
in vec3 fragWorld;
in vec4 fragColor;
in vec4 fragLight;

uniform vec4 colDiffuse;
uniform sampler2D shadowMap;
uniform float shadowTexel;  // 1 / shadow map size
uniform float biasUnit;     // one metre in shadow-map depth
uniform vec3 sunDir;        // towards the sun
uniform vec3 sunColor;
uniform vec3 skyColor;
uniform vec3 groundColor;
uniform vec3 fogColor;
uniform float fogStart;
uniform float fogEnd;
uniform vec3 camPos;

out vec4 finalColor;

vec3 toLinear(vec3 c) { return pow(c, vec3(2.2)); }

float shadow(vec3 n) {
  vec3 p = fragLight.xyz / fragLight.w * 0.5 + 0.5;
  if (p.x <= 0.0 || p.x >= 1.0 || p.y <= 0.0 || p.y >= 1.0 || p.z >= 1.0) return 1.0;
  float slope = clamp(1.0 - dot(n, sunDir), 0.0, 1.0);
  float bias = biasUnit * (0.08 + 0.5 * slope);
  float lit = 0.0;
  for (int x = -1; x <= 1; x++)
    for (int y = -1; y <= 1; y++) {
      float d = texture(shadowMap, p.xy + vec2(x, y) * shadowTexel * 1.2).r;
      lit += p.z - bias > d ? 0.0 : 1.0;
    }
  return lit / 9.0;
}

void main() {
  vec3 n = normalize(cross(dFdx(fragWorld), dFdy(fragWorld)));
  vec3 toCam = camPos - fragWorld;
  if (dot(n, toCam) < 0.0) n = -n;

  vec3 albedo = toLinear(fragColor.rgb * colDiffuse.rgb);
  float ndl = max(dot(n, sunDir), 0.0);
  float sh = ndl > 0.0 ? shadow(n) : 0.0;
  // Hemisphere ambient: sky from above, warm bounce from the ground.
  vec3 ambient = mix(groundColor, skyColor, n.y * 0.5 + 0.5);
  vec3 col = albedo * (sunColor * ndl * sh + ambient);
  // A soft rim on the side away from the sun, so silhouettes read.
  float rim = pow(1.0 - max(dot(n, normalize(toCam)), 0.0), 3.0);
  col += albedo * skyColor * rim * 0.35;

  // Gentle haze with distance from the camera.
  float dist = length(toCam);
  float fog = smoothstep(fogStart, fogEnd, dist);
  col = mix(col, toLinear(fogColor), fog * 0.85);

  // Filmic-ish curve, then back to sRGB.
  col = col / (col + vec3(0.75)) * 1.6;
  finalColor = vec4(pow(clamp(col, 0.0, 1.0), vec3(1.0 / 2.2)), 1.0);
}
