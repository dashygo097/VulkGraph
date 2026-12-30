#ifndef VULKGRAPH_COMPUTE_GLSL
#define VULKGRAPH_COMPUTE_GLSL

#define VULKGRAPH_LOCAL_SIZE(x, y, z) \
    layout(local_size_x = x, local_size_y = y, local_size_z = z) in

bool vgInBounds(uvec2 coord, uvec2 extent) {
    return all(lessThan(coord, extent));
}

bool vgInBounds(uvec3 coord, uvec3 extent) {
    return all(lessThan(coord, extent));
}

uint vgLinearIndex(uvec2 coord, uvec2 extent) {
    return coord.y * extent.x + coord.x;
}

uint vgLinearIndex(uvec3 coord, uvec3 extent) {
    return (coord.z * extent.y + coord.y) * extent.x + coord.x;
}

#endif
