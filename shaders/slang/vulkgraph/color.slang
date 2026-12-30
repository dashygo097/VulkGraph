module color;

public float3 vgSrgbToLinear(float3 srgb) {
    return select(srgb <= 0.04045, srgb / 12.92,
                  pow(max((srgb + 0.055) / 1.055, 0.0), 2.4));
}

public float3 vgLinearToSrgb(float3 linearColor) {
    return select(linearColor <= 0.0031308, 12.92 * linearColor,
                  1.055 * pow(max(linearColor, 0.0), 1.0 / 2.4) - 0.055);
}

public float3 vgToneMapFilmic(float3 linearColor) {
    return saturate(
        linearColor * (2.51 * linearColor + 0.03) /
            (linearColor * (2.43 * linearColor + 0.59) + 0.14));
}
