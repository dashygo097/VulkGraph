module compute;

public bool vgInBounds(uint2 coord, uint2 extent) {
    return all(coord < extent);
}

public bool vgInBounds(uint3 coord, uint3 extent) {
    return all(coord < extent);
}

public uint vgLinearIndex(uint2 coord, uint2 extent) {
    return coord.y * extent.x + coord.x;
}

public uint vgLinearIndex(uint3 coord, uint3 extent) {
    return (coord.z * extent.y + coord.y) * extent.x + coord.x;
}
