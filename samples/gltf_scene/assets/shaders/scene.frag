#version 450

layout(location = 0) in vec3 worldNormal;
layout(location = 1) in vec3 toEye;
layout(location = 2) flat in vec3 baseColor;
layout(location = 3) flat in vec3 emissive;
layout(location = 4) flat in vec2 metallicRoughness;
layout(location = 5) in vec4 lightPosition;
layout(location = 6) flat in vec3 lightDirection;
layout(location = 0) out vec4 color;

layout(set = 0, binding = 2) uniform sampler2D shadowMap;

const float Pi = 3.141592653589793;
const uint SampleCount = 32u;

vec3 environmentRadiance(vec3 direction) {
    float fill = smoothstep(0.80, 0.95,
        dot(direction, normalize(vec3(-0.23, -0.10, 1.0))));
    float rim = smoothstep(0.81, 0.95,
        dot(direction, normalize(vec3(0.16, 0.44, -0.88))));
    vec3 studio = mix(vec3(0.05, 0.06, 0.08), vec3(0.17, 0.20, 0.26),
                     0.5 + 0.5 * direction.y);
    return studio + fill * vec3(0.9, 1.0, 1.2)
                  + rim * vec3(1.2, 1.5, 2.2);
}

vec3 fresnelSchlick(vec3 f0, float cosine) {
    return f0 + (1.0 - f0) * pow(1.0 - clamp(cosine, 0.0, 1.0), 5.0);
}

float smithVisibility(float nDotV, float nDotL, float alphaSquared) {
    float view = nDotL * sqrt(nDotV * nDotV * (1.0 - alphaSquared) + alphaSquared);
    float light = nDotV * sqrt(nDotL * nDotL * (1.0 - alphaSquared) + alphaSquared);
    return 0.5 / max(view + light, 1e-6);
}

float keyVisibility(float nDotL) {
    vec3 projected = lightPosition.xyz / lightPosition.w;
    vec2 uv = projected.xy * 0.5 + 0.5;
    if (projected.z <= 0.0 || projected.z >= 1.0 ||
        any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) {
        return 1.0;
    }

    vec2 texel = 1.5 / vec2(textureSize(shadowMap, 0));
    float depth = projected.z - (0.00018 + 0.00035 * (1.0 - nDotL));
    float visibility = 0.0;
    for (int y = -2; y <= 2; ++y) {
        for (int x = -2; x <= 2; ++x) {
            visibility += step(depth, texture(shadowMap, uv + vec2(x, y) * texel).r);
        }
    }
    return visibility / 25.0;
}

void main() {
    vec3 view = normalize(toEye);
    vec3 normal = normalize(worldNormal);
    normal = faceforward(normal, -view, normal);
    float nDotV = max(dot(normal, view), 1e-4);
    float metallic = clamp(metallicRoughness.x, 0.0, 1.0);
    float roughness = clamp(metallicRoughness.y, 0.045, 1.0);
    float alpha = roughness * roughness;
    float alphaSquared = alpha * alpha;
    vec3 f0 = mix(vec3(0.04), baseColor, metallic);

    vec3 axis = abs(normal.z) < 0.999 ? vec3(0.0, 0.0, 1.0)
                                      : vec3(1.0, 0.0, 0.0);
    vec3 tangent = normalize(cross(axis, normal));
    mat3 basis = mat3(tangent, cross(normal, tangent), normal);
    vec3 reflectedLight = vec3(0.0);

    for (uint i = 0u; i < SampleCount; ++i) {
        float u = (float(i) + 0.5) / float(SampleCount);
        float phi = 2.0 * Pi * float(bitfieldReverse(i)) * (1.0 / 4294967296.0);
        vec2 azimuth = vec2(cos(phi), sin(phi));

        // The cosine sampling density cancels the Lambert cosine and 1/pi.
        vec3 diffuseDirection = basis * vec3(azimuth * sqrt(u), sqrt(1.0 - u));
        vec3 diffuseHalf = normalize(view + diffuseDirection);
        vec3 diffuseFresnel = fresnelSchlick(f0, dot(view, diffuseHalf));
        reflectedLight += environmentRadiance(diffuseDirection) * baseColor
            * (1.0 - metallic) * (1.0 - diffuseFresnel);

        // GGX half-vector sampling cancels the distribution term in the BRDF.
        float nDotH = sqrt((1.0 - u) / (1.0 + (alphaSquared - 1.0) * u));
        vec3 halfVector = basis * vec3(azimuth * sqrt(max(1.0 - nDotH * nDotH, 0.0)),
                                      nDotH);
        float vDotH = dot(view, halfVector);
        vec3 specularDirection = reflect(-view, halfVector);
        float nDotL = dot(normal, specularDirection);
        if (vDotH > 0.0 && nDotL > 0.0) {
            float weight = smithVisibility(nDotV, nDotL, alphaSquared)
                         * (4.0 * vDotH * nDotL / nDotH);
            reflectedLight += environmentRadiance(specularDirection)
                * fresnelSchlick(f0, vDotH) * weight;
        }
    }

    vec3 hdr = reflectedLight / float(SampleCount) + emissive;
    vec3 light = normalize(lightDirection);
    float nDotL = max(dot(normal, light), 0.0);
    if (nDotL > 0.0) {
        vec3 halfVector = normalize(view + light);
        float nDotH = max(dot(normal, halfVector), 0.0);
        float denominator = 1.0 + (alphaSquared - 1.0) * nDotH * nDotH;
        float distribution = alphaSquared / (Pi * denominator * denominator);
        vec3 fresnel = fresnelSchlick(f0, dot(view, halfVector));
        vec3 specular = distribution * smithVisibility(nDotV, nDotL, alphaSquared)
                      * fresnel;
        vec3 diffuse = (1.0 - fresnel) * (1.0 - metallic) * baseColor / Pi;
        hdr += (diffuse + specular) * vec3(4.5, 3.9, 3.3)
             * nDotL * keyVisibility(nDotL);
    }
    vec3 display = clamp((hdr * (2.51 * hdr + 0.03)) /
                         (hdr * (2.43 * hdr + 0.59) + 0.14), 0.0, 1.0);
    color = vec4(display, 1.0);
}
