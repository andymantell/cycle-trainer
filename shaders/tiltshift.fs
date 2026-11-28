#version 330
// The tilt-shift lens: a blur that grows with distance above and below a
// sharp band across the screen, run twice (across, then down). The second
// pass also does the grade: a little extra saturation and a vignette.
in vec2 fragTexCoord;
in vec4 fragColor;

uniform sampler2D texture0;
uniform vec2 resolution;
uniform vec2 direction;   // (1,0) then (0,1)
uniform float focusY;     // 0 bottom .. 1 top, in texture coordinates
uniform float bandHalf;   // half height of the sharp band
uniform float maxRadius;  // blur radius in pixels at full strength
uniform int grade;        // 1 on the final pass

out vec4 finalColor;

void main() {
  float d = abs(fragTexCoord.y - focusY);
  float amount = smoothstep(bandHalf, bandHalf + 0.32, d);
  float radius = maxRadius * amount;
  vec2 stepPx = direction / resolution;
  vec3 sum = vec3(0.0);
  float wsum = 0.0;
  // 13 taps spread over the radius, with Gaussian weights.
  for (int i = -6; i <= 6; i++) {
    float t = float(i) / 6.0;
    float w = exp(-t * t * 2.0);
    sum += texture(texture0, fragTexCoord + stepPx * t * radius).rgb * w;
    wsum += w;
  }
  vec3 col = sum / wsum;
  if (grade == 1) {
    float l = dot(col, vec3(0.299, 0.587, 0.114));
    col = mix(vec3(l), col, 1.08);
    col = (col - 0.5) * 1.05 + 0.5;
    vec2 v = fragTexCoord - 0.5;
    col *= 1.0 - dot(v, v) * 0.55;
  }
  finalColor = vec4(clamp(col, 0.0, 1.0), 1.0);
}
