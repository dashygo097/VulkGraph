#version 450

layout(set = 0, binding = 0) uniform sampler2D image;

layout(location = 0) in vec2 texCoord;
layout(location = 1) in vec4 tint;

layout(location = 0) out vec4 outColor;

#if defined(VULKGRAPH_UI_PREVIEW)
layout(set = 1, binding = 0, std140) uniform DisplayUBO {
  int channel;
  int depth;
  int toneMap;
  int encodeSrgb;
  float exposure;
  float depthMin;
  float depthMax;
  float padding;
} display;
vec3 encode(vec3 v) {
  return mix(1.055 * pow(v, vec3(1.0 / 2.4)) - 0.055,
    12.92 * v, lessThanEqual(v, vec3(0.0031308)));
}

vec3 decode(vec3 v) {
  return mix(pow((v + 0.055) / 1.055, vec3(2.4)),
    v / 12.92, lessThanEqual(v, vec3(0.04045)));
}

vec4 preview() {
  vec4 value = textureLod(image, texCoord, 0);
  if (any(isnan(value)) || any(isinf(value))) {
    return vec4(1, 0, 1, 1);
  }
  if (display.depth != 0) {
    value = vec4(vec3(clamp((value.r - display.depthMin) /
              max(display.depthMax - display.depthMin, 1e-7), 0, 1)), 1);
  } else if (display.channel == 5) {
    value = vec4(vec3(clamp(value.a, 0, 1)), 1);
  } else {
    value.rgb = max(value.rgb * exp2(display.exposure), vec3(0));
    if (display.toneMap != 0)
      value.rgb = value.rgb / (vec3(1) + value.rgb);
    if (display.channel >= 2)
      value = vec4(vec3(value[display.channel - 2]), 1);
    else if (display.channel == 1)
      value.a = 1;
  }
  if (display.encodeSrgb > 0)
    value.rgb = encode(max(value.rgb, vec3(0)));
  else if (display.encodeSrgb < 0)
    value.rgb = decode(clamp(value.rgb, 0, 1));
  return vec4(value.rgb, clamp(value.a, 0, 1));
}
#endif

void main() {
  #if defined(VULKGRAPH_UI_PREVIEW)
  outColor = tint * preview();
  #else
  outColor = tint * texture(image, texCoord);
  #endif
}
