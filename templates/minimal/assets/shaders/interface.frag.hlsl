// Supplies the existing UI fragment role through the project's declared shader interface.
// Keep premultiplied linear output and the engine's uniform layout.
#include "conventions.hlsli"
#include "palette.hlsli"
Texture2D<float4> image : SOMNIUM_TEXTURE(0);
SamplerState imageSampler : SOMNIUM_SAMPLER(0);
cbuffer Paint : SOMNIUM_UNIFORM(0) {
    float4 tint;
    float4 mode;
};
float4 psMain(float2 uv : TEXCOORD0) : SV_Target0 {
    float4 texel = image.Sample(imageSampler, uv);
    float coverage = tint.a * (mode.x != 0 ? texel.r : texel.a);
    float3 rgb = tint.rgb * (mode.x != 0 ? float3(1, 1, 1) : texel.rgb);
    return float4(rgb * coverage * BALISE_BRIGHTNESS, coverage);
}
