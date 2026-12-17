#version 450

layout(set = 0, binding = 0) uniform sampler2D sceneColor;
layout(set = 0, binding = 1) uniform sampler2D bloom;
layout(set = 0, binding = 2) uniform samplerCube environmentMap;

layout(set = 0, binding = 3, std140) uniform FrameUBO {
    mat4 viewProjection;
    mat4 skyFromClip;
    mat4 lightViewProjection;
    vec4 eyeInScene;
    vec4 lightPosition;
} frame;

layout(location = 0) in vec2 fragUV;
layout(location = 0) out vec4 color;

vec3 toneMap(vec3 linearColor) {
    return clamp(
        linearColor * (2.51 * linearColor + 0.03) /
            (linearColor * (2.43 * linearColor + 0.59) + 0.14),
        0.0, 1.0);
}

void main() {
    vec4 scene = texture(sceneColor, fragUV);
    vec3 ray = (frame.skyFromClip * vec4(fragUV * 2.0 - 1.0, 1.0, 1.0)).xyz;
    vec3 sky = texture(environmentMap, ray).rgb;
    vec3 radiance = scene.rgb / max(scene.a, 0.0001);
    radiance += 0.24 * texture(bloom, fragUV).rgb;
    color = vec4(mix(sky, toneMap(radiance), scene.a), 1.0);
}
