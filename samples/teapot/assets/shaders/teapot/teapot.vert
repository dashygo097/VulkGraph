#version 450

layout(set = 0, binding = 0) uniform CameraUBO {
  mat4 view;
  mat4 proj;
} camera;

layout(set = 0, binding = 1) uniform ModelUBO {
  mat4 model;
} object;

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inTexCoord;

layout(location = 0) out vec3 fragNormal;
layout(location = 1) out vec3 fragViewPos;
layout(location = 2) out vec2 fragTexCoord;

void main() {
  mat4 modelView = camera.view * object.model;
  vec4 viewPos = modelView * vec4(inPosition, 1.0);
  mat3 normalMatrix = transpose(inverse(mat3(modelView)));

  gl_Position = camera.proj * viewPos;
  fragNormal = normalize(normalMatrix * inNormal);
  fragViewPos = viewPos.xyz;
  fragTexCoord = inTexCoord;
}
