#version 450

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 color;

layout(set = 0, binding = 0, std140) uniform CameraUBO {
    mat4 view;
    mat4 proj;
} camera;

layout(set = 0, binding = 1, std140) uniform ModelUBO {
    mat4 model;
} object;

layout(location = 0) out vec3 vertexColor;

void main() {
    gl_Position = camera.proj * camera.view * object.model * vec4(position, 1.0);
    vertexColor = color;
}
