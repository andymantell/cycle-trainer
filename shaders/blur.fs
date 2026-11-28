#version 330
// One direction of a Gaussian blur, 13 taps; run across then down at half
// resolution for the tilt-shift's out-of-focus image.
in vec2 fragTexCoord;
uniform sampler2D texture0;
uniform vec2 step;  // one tap, in texture coordinates
out vec4 finalColor;
void main() {
  vec3 sum = vec3(0.0);
  float wsum = 0.0;
  for (int i = -6; i <= 6; i++) {
    float t = float(i) / 6.0;
    float w = exp(-t * t * 2.0);
    sum += texture(texture0, fragTexCoord + step * float(i)).rgb * w;
    wsum += w;
  }
  finalColor = vec4(sum / wsum, 1.0);
}
