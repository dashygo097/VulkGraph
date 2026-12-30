module depth;

public float4 vgViewFromNdc(float2 ndcXY, float depth,
                            float4x4 inverseProjection) {
    return mul(inverseProjection, float4(ndcXY, depth, 1.0));
}
