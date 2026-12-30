#version 450
#extension GL_GOOGLE_include_directive : require

#include <vulkgraph/color.glsl>

layout(set = 0, binding = 0) uniform sampler2D sceneColor;
layout(set = 0, binding = 1) uniform sampler2D bloom;
layout(set = 0, binding = 2) uniform samplerCube environmentMap;

layout(set = 0, binding = 3, std140) uniform CameraUBO {
    mat4 viewProjection;
    mat4 skyFromClip;
    vec4 eyeInScene;
} camera;

layout(location = 0) in vec2 fragUV;
layout(location = 0) out vec4 color;

void main() {
    vec4 scene = texture(sceneColor, fragUV);
    vec3 ray = (camera.skyFromClip * vec4(fragUV * 2.0 - 1.0, 1.0, 1.0)).xyz;
    vec3 sky = texture(environmentMap, ray).rgb;
    vec3 radiance = scene.rgb / max(scene.a, 0.0001);
    radiance += 0.24 * texture(bloom, fragUV).rgb;
    color = vec4(mix(sky, vgToneMapFilmic(radiance), scene.a), 1.0);
}
