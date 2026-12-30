#ifndef VULKGRAPH_BRDF_GLSL
#define VULKGRAPH_BRDF_GLSL

vec3 vgFresnelSchlick(vec3 f0, float vDotH) {
    float x = 1.0 - clamp(vDotH, 0.0, 1.0);
    return f0 + (1.0 - f0) * (x * x * x * x * x);
}

float vgDistributionGgx(float nDotH, float alpha) {
    float alpha2 = alpha * alpha;
    float d = (1.0 - nDotH * nDotH) + nDotH * nDotH * alpha2;
    return d > 0.0 ? (alpha2 / d) / (3.141592653589793 * d) : 0.0;
}

float vgVisibilitySmithGgx(float nDotV, float nDotL, float alpha) {
    float alpha2 = alpha * alpha;
    float view = nDotL * sqrt(nDotV * nDotV * (1.0 - alpha2) + alpha2);
    float light = nDotV * sqrt(nDotL * nDotL * (1.0 - alpha2) + alpha2);
    float denominator = view + light;
    return denominator > 0.0 ? 0.5 / denominator : 0.0;
}

#endif
