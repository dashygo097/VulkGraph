#ifndef VULKGRAPH_DEPTH_GLSL
#define VULKGRAPH_DEPTH_GLSL

vec4 vgViewFromNdc(vec2 ndcXY, float depth, mat4 inverseProjection) {
    return inverseProjection * vec4(ndcXY, depth, 1.0);
}

#endif
