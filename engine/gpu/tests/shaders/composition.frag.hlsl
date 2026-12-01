// Converts coverage and straight linear color to premultiplied output once.
// The independent CPU test checks two overlapping layers and final sRGB encoding.
#include "conventions.hlsli"
Texture2D<float4> coverage : SOMNIUM_TEXTURE(0);
SamplerState coverageSampler : SOMNIUM_SAMPLER(0);
cbuffer Draw : SOMNIUM_UNIFORM(0) { float4 color; };
float4 psMain(float2 uv : TEXCOORD0) : SV_Target0 {
    float alpha = color.a * coverage.Sample(coverageSampler, uv).r;
    return float4(color.rgb * alpha, alpha);
}
