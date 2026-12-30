#ifndef VULKGRAPH_COLOR_GLSL
#define VULKGRAPH_COLOR_GLSL

vec3 vgSrgbToLinear(vec3 srgb) {
    return mix(pow(max((srgb + 0.055) / 1.055, vec3(0.0)), vec3(2.4)),
        srgb / 12.92, lessThanEqual(srgb, vec3(0.04045)));
}

vec3 vgLinearToSrgb(vec3 linearColor) {
    return mix(1.055 * pow(max(linearColor, vec3(0.0)), vec3(1.0 / 2.4)) - 0.055,
        12.92 * linearColor, lessThanEqual(linearColor, vec3(0.0031308)));
}

vec3 vgToneMapFilmic(vec3 linearColor) {
    return clamp(
        linearColor * (2.51 * linearColor + 0.03) /
            (linearColor * (2.43 * linearColor + 0.59) + 0.14),
        0.0, 1.0);
}

#endif
