// Changes the UI color while preserving its production layout, or changes the tint type.
// Test-only candidates exercise the real publication consumer and linear composition.
#include "conventions.hlsli"
Texture2D<float4> image : SOMNIUM_TEXTURE(0);
SamplerState imageSampler : SOMNIUM_SAMPLER(0);
cbuffer Paint : SOMNIUM_UNIFORM(0) {
#if defined(RELOAD_LAYOUT)
    float3 tint;
    float padding;
#else
    float4 tint;
#endif
    float4 mode;
};
float4 psMain(float2 uv : TEXCOORD0) : SV_Target0 {
    float4 texel = image.Sample(imageSampler, uv);
#if defined(RELOAD_LAYOUT)
    float4 paint = float4(tint, padding);
#else
    float4 paint = tint;
#endif
    float4 color = mode.x > 0.5 ? float4(paint.rgb, paint.a * texel.r) : paint * texel;
    return float4(color.grb * color.a, color.a);
}
