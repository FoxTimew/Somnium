// Samples linear coverage or hardware-decoded sRGB color, then premultiplies once.
// The pass stores linear RGBA16F; the final resolve performs the sole sRGB encoding.
#include "conventions.hlsli"
Texture2D<float4> image : SOMNIUM_TEXTURE(0);
SamplerState imageSampler : SOMNIUM_SAMPLER(0);
cbuffer Paint : SOMNIUM_UNIFORM(0) {
    float4 tint;
    float4 mode;
};
float4 psMain(float2 uv : TEXCOORD0) : SV_Target0 {
    float4 sampled = image.Sample(imageSampler, uv);
    float alpha = tint.a * (mode.x != 0 ? sampled.r : sampled.a);
    float3 color = tint.rgb * (mode.x != 0 ? float3(1, 1, 1) : sampled.rgb);
    return float4(color * alpha, alpha);
}
