#version 450

struct Instance {
    mat4 model;
    vec4 baseColor;
    vec4 emissive;
    vec2 metallicRoughness;
};

layout(set = 0, binding = 0, std140) uniform SceneUBO {
    mat4 viewProjection;
    vec4 eyePosition;
    Instance instances[16];
} scene;

layout(set = 0, binding = 1, std140) uniform LightUBO {
    mat4 viewProjection;
    vec4 direction;
} keyLight;

layout(location = 0) in vec3 position;

#ifndef SHADOW_PASS
layout(location = 1) in vec3 normal;

layout(location = 0) out vec3 worldNormal;
layout(location = 1) out vec3 toEye;
layout(location = 2) flat out vec3 baseColor;
layout(location = 3) flat out vec3 emissive;
layout(location = 4) flat out vec2 metallicRoughness;
layout(location = 5) out vec4 lightPosition;
layout(location = 6) flat out vec3 lightDirection;
#endif

void main() {
    Instance object = scene.instances[gl_InstanceIndex];
    vec4 worldPosition = object.model * vec4(position, 1.0);
    #ifdef SHADOW_PASS
    gl_Position = keyLight.viewProjection * worldPosition;
    #else
    gl_Position = scene.viewProjection * worldPosition;
    worldNormal = transpose(inverse(mat3(object.model))) * normal;
    toEye = scene.eyePosition.xyz - worldPosition.xyz;
    baseColor = object.baseColor.rgb;
    emissive = object.emissive.rgb;
    metallicRoughness = object.metallicRoughness;
    lightPosition = keyLight.viewProjection * worldPosition;
    lightDirection = keyLight.direction.xyz;
    #endif
}
