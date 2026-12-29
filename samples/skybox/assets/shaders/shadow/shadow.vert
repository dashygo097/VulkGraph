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

layout(set = 0, binding = 0, std140) uniform LightUBO {
    mat4 viewProjection;
    vec4 position;
} light;

layout(set = 0, binding = 1, std140) uniform ExhibitsUBO {
    Exhibit values[8];
} exhibits;

layout(location = 0) in vec3 position;

void main() {
    Exhibit exhibit = exhibits.values[gl_InstanceIndex];
    if (exhibit.castsShadow == 0u) {
        gl_Position = vec4(0.0, 0.0, 2.0, 1.0);
        return;
    }
    gl_Position = light.viewProjection * exhibit.model * vec4(position, 1.0);
}
