#version 450

struct Material {
    vec4 baseColor;
    vec4 emission;
    float roughness;
    float metallic;
    float tileScale;
};

struct Exhibit {
    mat4 model;
    Material material;
    uint castsShadow;
};

layout(set = 0, binding = 0, std140) uniform CameraUBO {
    mat4 viewProjection;
    mat4 skyFromClip;
    vec4 eyeInScene;
} camera;

layout(set = 0, binding = 1, std140) uniform ExhibitsUBO {
    Exhibit values[8];
} exhibits;

layout(location = 0) in vec3 position;

void main() {
    vec4 local = exhibits.values[gl_InstanceIndex].model * vec4(position, 1.0);
    gl_Position = camera.viewProjection * local;
    gl_Position.z -= 0.00001 * gl_Position.w;
}
