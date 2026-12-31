in vec2 uv;

out vec4 color;

uniform sampler2D ColorMap;
uniform vec2 Step;  // zero: a plain copy

// the weights of the game's own blur; two neighbours are read at once, between them
const float W0 = 0.3992;
const float W12 = 0.2421 + 0.05402;
const float O12 = (0.2421 + 2.0 * 0.05402) / (0.2421 + 0.05402);
const float W3 = 0.004433;

void main() {
  // with a zero step every read is the same point, so the sum over its weights is the plain picture
  vec3 c = texture(ColorMap, uv).rgb * W0;
  c += (texture(ColorMap, uv + Step * O12).rgb + texture(ColorMap, uv - Step * O12).rgb) * W12;
  c += (texture(ColorMap, uv + Step * 3.0).rgb + texture(ColorMap, uv - Step * 3.0).rgb) * W3;
  if (Step == vec2(0.0)) c /= W0 + 2.0 * W12 + 2.0 * W3;
  color = vec4(c, 1.0);
}
