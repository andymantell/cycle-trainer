#version 330
in vec3 fragWorld;
in vec4 fragColor;
in vec4 fragLight;
in vec3 fragNormal;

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
uniform vec4 horizon;  // xy: centre (x, z); z, w: haze from, haze full
uniform vec3 camPos;
uniform float water;  // 1 while drawing the lakes
uniform float time;
uniform float ghost;  // > 0 while drawing the ghost rider: how solid it is
uniform vec4 peek;    // xyz: the rider; w: metres (0: off). See below.
uniform float smoothShade;  // 1 while drawing land that has a normal per vertex
uniform float glow;         // night: how much of their own light the brightest colours give

out vec4 finalColor;

vec3 toLinear(vec3 c) { return pow(c, vec3(2.2)); }

// The haze colour before the tone curve, so that full haze comes out as
// exactly the sky's horizon colour.
vec3 hazeColour() {
  vec3 f = min(toLinear(fogColor), vec3(1.5));
  return 0.75 * f / (1.6 - f);
}

// How much haze: a little with distance from the camera, and all of it
// towards the edge of the land.
float haze() {
  float near = smoothstep(fogStart, fogEnd, length(camPos - fragWorld)) * 0.85;
  float far = smoothstep(horizon.z, horizon.w, length(fragWorld.xz - horizon.xy));
  return max(near, far);
}

float shadow(vec3 n) {
  vec3 p = fragLight.xyz / fragLight.w * 0.5 + 0.5;
  if (p.x <= 0.0 || p.x >= 1.0 || p.y <= 0.0 || p.y >= 1.0 || p.z >= 1.0) return 1.0;
  float slope = clamp(1.0 - dot(n, sunDir), 0.0, 1.0);
  // Tuned at 2048 texels; a coarser map (Low quality) needs it as much
  // bigger as its texels are, or the ground stripes with its own shadow.
  float bias = biasUnit * (0.08 + 0.5 * slope) * max(shadowTexel * 2048.0, 1.0);
  float lit = 0.0;
  for (int x = -1; x <= 1; x++)
    for (int y = -1; y <= 1; y++) {
      float d = texture(shadowMap, p.xy + vec2(x, y) * shadowTexel * 1.2).r;
      lit += p.z - bias > d ? 0.0 : 1.0;
    }
  return lit / 9.0;
}

void main() {
  // Looking down on singletrack in the woods, the trees between the camera
  // and the rider would hide them: so a tube of clear air is kept along
  // that line of sight. Only the parts of plants that sway (alpha below 1:
  // a tree from its trunk's first metre up) are cut, so the trunks' feet
  // still stand where the trees are, and their shadows still fall.
  if (peek.w > 0.0 && fragColor.a < 0.995) {
    vec3 ray = peek.xyz - camPos;
    float len = length(ray);
    ray /= len;
    float along = dot(fragWorld - camPos, ray);
    if (along < len + 1.0) {
      float off = length(fragWorld - camPos - ray * along);
      // A ragged edge, two pixels coarse, rather than a hard circle.
      float dither = mod(floor(gl_FragCoord.x * 0.5) + floor(gl_FragCoord.y * 0.5), 2.0);
      if (off < peek.w * (0.8 + 0.2 * dither)) discard;
    }
  }
  vec3 toCam = camPos - fragWorld;
  vec3 n;
  if (smoothShade > 0.5) {
    n = normalize(fragNormal);
  } else {
    n = normalize(cross(dFdx(fragWorld), dFdy(fragWorld)));
    if (dot(n, toCam) < 0.0) n = -n;
  }

  vec3 albedo = toLinear(fragColor.rgb * colDiffuse.rgb);
  if (water > 0.5 && n.y > 0.9) {
    // Ripples: a normal from a few sliding waves, the sky's colour at a
    // glancing angle, and the sun's glint.
    vec2 p = fragWorld.xz;
    vec2 w = vec2(sin(p.x * 0.35 + time * 1.1) + sin(p.y * 0.5 - time * 0.8) * 0.6,
                  cos(p.y * 0.3 + time * 0.9) + cos((p.x + p.y) * 0.45 + time * 1.3) * 0.5);
    n = normalize(vec3(w.x * 0.06, 1.0, w.y * 0.06));
    vec3 v = normalize(camPos - fragWorld);
    float fres = pow(1.0 - max(dot(n, v), 0.0), 3.0);
    vec3 h = normalize(v + sunDir);
    float glint = pow(max(dot(n, h), 0.0), 120.0) * 2.5;
    vec3 col = mix(albedo * (sunColor * 0.6 + skyColor), skyColor * 1.6, fres * 0.7) + sunColor * glint * shadow(n);
    col = mix(col, hazeColour(), haze());
    col = col / (col + vec3(0.75)) * 1.6;
    finalColor = vec4(pow(clamp(col, 0.0, 1.0), vec3(1.0 / 2.2)), 1.0);
    return;
  }
  float ndl = max(dot(n, sunDir), 0.0);
  float sh = ndl > 0.0 ? shadow(n) : 0.0;
  // Hemisphere ambient: sky from above, warm bounce from the ground.
  vec3 ambient = mix(groundColor, skyColor, n.y * 0.5 + 0.5);
  vec3 col = albedo * (sunColor * ndl * sh + ambient);
  // A soft rim on the side away from the sun, so silhouettes read.
  float rim = pow(1.0 - max(dot(n, normalize(toCam)), 0.0), 3.0);
  col += albedo * skyColor * rim * 0.35;

  // At night the brightest colours are lights: neon, lit windows, lamps,
  // the paint on the road in a headlamp. They shine whatever the moon does.
  if (glow > 0.0) {
    float bright = max(max(fragColor.r, fragColor.g), fragColor.b);
    col += albedo * glow * 1.8 * smoothstep(0.86, 0.97, bright);
  }

  // The ghost: pale and see-through, with a glow round its edges.
  float alpha = 1.0;
  if (ghost > 0.0) {
    col = mix(col, vec3(0.75, 0.92, 1.1), 0.55) + vec3(0.35, 0.5, 0.7) * rim;
    alpha = ghost + (1.0 - ghost) * rim * 0.6;
  }

  col = mix(col, hazeColour(), haze());

  // Filmic-ish curve, then back to sRGB.
  col = col / (col + vec3(0.75)) * 1.6;
  finalColor = vec4(pow(clamp(col, 0.0, 1.0), vec3(1.0 / 2.2)), alpha);
}
