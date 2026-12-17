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
};

layout(set = 0, binding = 0, std140) uniform FrameUBO {
    mat4 viewProjection;
    mat4 skyFromClip;
    mat4 lightViewProjection;
    vec4 eyeInScene;
    vec4 lightPosition;
} frame;

layout(set = 0, binding = 1, std140) uniform ExhibitsUBO {
    Exhibit values[8];
} exhibits;

layout(location = 0) in vec3 position;

void main() {
    gl_Position = frame.lightViewProjection *
            exhibits.values[gl_InstanceIndex].model * vec4(position, 1.0);
}
