#version 450

layout(location = 0) in vec2 position;
layout(location = 1) in vec2 uv;
layout(location = 2) in vec4 color;

layout(location = 0) out vec2 texCoord;
layout(location = 1) out vec4 tint;

layout(push_constant) uniform Projection {
  vec2 scale;
  vec2 translate;
} projection;

void main() {
  texCoord = uv;
  tint = color;
  gl_Position = vec4(position * projection.scale + projection.translate, 0, 1);
}
