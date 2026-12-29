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

layout(set = 0, binding = 2) uniform sampler2D shadowDepth;
layout(set = 0, binding = 3) uniform samplerCube environmentMap;

layout(set = 0, binding = 4, std140) uniform LightUBO {
    mat4 viewProjection;
    vec4 position;
} light;

layout(location = 0) in vec3 scenePosition;
layout(location = 1) in vec3 sceneNormal;
layout(location = 2) flat in int exhibitIndex;
layout(location = 0) out vec4 color;

const float Pi = 3.14159265;

vec3 fresnel(vec3 f0, float cosine) {
    return f0 + (1.0 - f0) * pow(1.0 - clamp(cosine, 0.0, 1.0), 5.0);
}

vec3 directLight(vec3 normal, vec3 view, vec3 light, vec3 albedo,
    float roughness, float metallic) {
    float NoL = max(dot(normal, light), 0.0);
    if (NoL == 0.0) {
        return vec3(0.0);
    }
    float NoV = max(dot(normal, view), 0.0001);
    vec3 halfVector = normalize(view + light);
    float NoH = clamp(dot(normal, halfVector), 0.0, 1.0);
    float VoH = clamp(dot(view, halfVector), 0.0, 1.0);

    float alpha = roughness * roughness;
    float alphaSq = alpha * alpha;
    float term = NoH * NoH * (alphaSq - 1.0) + 1.0;
    float distribution = alphaSq / (Pi * term * term);
    float k = (roughness + 1.0) * (roughness + 1.0) * 0.125;
    float visibility = NoV / mix(NoV, 1.0, k) * NoL / mix(NoL, 1.0, k);
    vec3 F = fresnel(mix(vec3(0.04), albedo, metallic), VoH);

    vec3 diffuse = (1.0 - F) * (1.0 - metallic) * albedo / Pi;
    vec3 specular = distribution * visibility * F / max(4.0 * NoV * NoL, 0.0001);
    return (diffuse + specular) * NoL;
}

float shadowVisibility(vec3 normal) {
    vec4 clip = light.viewProjection *
            vec4(scenePosition + normal * 0.014, 1.0);
    if (clip.w <= 0.0) {
        return 1.0;
    }

    vec3 projected = clip.xyz / clip.w;
    vec2 uv = projected.xy * 0.5 + 0.5;
    if (projected.z < 0.0 || projected.z > 1.0 ||
            any(lessThan(uv, vec2(0))) || any(greaterThan(uv, vec2(1)))) {
        return 1.0;
    }

    vec2 texel = 1.8 / vec2(textureSize(shadowDepth, 0));
    float visibility = 0.0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            float depth = texture(shadowDepth, uv + vec2(x, y) * texel).r;
            visibility += step(projected.z, depth);
        }
    }
    return visibility / 9.0;
}

vec3 reflectedLight(vec3 direction, float roughness) {
    vec3 axis = abs(direction.y) < 0.99 ? vec3(0, 1, 0) : vec3(1, 0, 0);
    vec3 tangent = normalize(cross(axis, direction));
    vec3 bitangent = cross(direction, tangent);
    float spread = roughness * roughness * 0.65;
    vec3 environment = 0.4 * texture(environmentMap, direction).rgb;
    environment += 0.15 * texture(environmentMap, direction + spread * tangent).rgb;
    environment += 0.15 * texture(environmentMap, direction - spread * tangent).rgb;
    environment += 0.15 * texture(environmentMap, direction + spread * bitangent).rgb;
    environment += 0.15 * texture(environmentMap, direction - spread * bitangent).rgb;

    float intensity = dot(environment, vec3(0.2126, 0.7152, 0.0722));
    vec3 reflection = vec3(0.39, 0.44, 0.52) * (0.75 + 0.50 * intensity);
    float entrance = smoothstep(0.50 - spread, 0.96, -direction.z);
    reflection += entrance * vec3(0.36, 0.43, 0.56);

    if (direction.y > 0.001) {
        float distance = (5.487 - scenePosition.y) / direction.y;
        vec2 hit = scenePosition.xz + distance * direction.xz;
        vec2 edge = abs(hit - vec2(2.78, 2.795)) - vec2(0.65, 0.525);
        float highlight =
            1.0 - smoothstep(0.0, 0.12 + roughness * 0.7, max(edge.x, edge.y));
        reflection += highlight * vec3(2.8, 2.2, 1.5);
    }
    return reflection;
}

void main() {
    Material material = exhibits.values[exhibitIndex].material;
    vec3 view = normalize(camera.eyeInScene.xyz - scenePosition);
    vec3 flatNormal = cross(dFdx(scenePosition), dFdy(scenePosition));
    vec3 normal = dot(sceneNormal, sceneNormal) > 0.01 ? sceneNormal : flatNormal;
    normal *= inversesqrt(max(dot(normal, normal), 1e-20));
    normal = faceforward(normal, -view, normal);

    vec3 albedo = material.baseColor.rgb;
    float roughness = material.roughness;
    if (material.tileScale > 0.0) {
        vec2 plane = abs(normal.y) > 0.8 ? scenePosition.xz : scenePosition.xy;
        vec2 tiled = plane * material.tileScale;
        vec2 grid = abs(fract(tiled + 0.5) - 0.5);
        vec2 width = max(fwidth(tiled), vec2(0.001));
        vec2 seams = 1.0 - smoothstep(vec2(0.012), vec2(0.012) + width, grid);
        float grout = max(seams.x, seams.y);
        float shade = fract(dot(floor(tiled), vec2(0.7549, 0.5698)));
        albedo *= mix(0.93 + 0.11 * shade, 0.64, grout);
        roughness = mix(roughness, 0.87, grout);
    }

    vec3 toKey = light.position.xyz - scenePosition;
    vec3 keyDirection = normalize(toKey);
    float spot = smoothstep(0.54, 0.73, keyDirection.y);
    vec3 radiance = vec3(49.0, 39.0, 28.0) / (1.0 + dot(toKey, toKey));
    vec3 lighting = directLight(normal, view, keyDirection, albedo, roughness,
            material.metallic) *
            radiance * spot * shadowVisibility(normal);

    vec3 toFill = vec3(1.5, 3.4, -1.6) - scenePosition;
    vec3 fill = vec3(8.0, 12.0, 20.0) / (1.0 + dot(toFill, toFill));
    lighting += directLight(normal, view, normalize(toFill), albedo, roughness,
            material.metallic) * fill;

    vec3 bounce = mix(vec3(0.085, 0.15, 0.135), vec3(0.19, 0.093, 0.075),
            clamp(scenePosition.x / 5.56, 0.0, 1.0));
    lighting += bounce * albedo * (1.0 - material.metallic);

    vec3 f0 = mix(vec3(0.04), albedo, material.metallic);
    vec3 reflected = reflectedLight(reflect(-view, normal), roughness);
    lighting += reflected * fresnel(f0, max(dot(normal, view), 0.0)) *
            mix(0.78, 0.30, roughness);

    color = vec4(lighting + material.emission.rgb, 1.0);
}
