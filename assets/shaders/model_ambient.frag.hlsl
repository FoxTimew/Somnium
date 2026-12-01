// Adds gameplay ambient light to the Lambert model in linear color space.
// Pass mode preserves the legacy oracle while clamping the linear composition to SDR.
#include "conventions.hlsli"
#include "color.hlsli"
Texture2D<float4> baseColorTexture : SOMNIUM_TEXTURE(0);
SamplerState baseColorSampler : SOMNIUM_SAMPLER(0);
cbuffer Frame : SOMNIUM_UNIFORM(0) { float4 lightAndEncode; };
cbuffer Material : SOMNIUM_UNIFORM(1) { float4 baseColorFactor; };
cbuffer AmbientFrame : SOMNIUM_UNIFORM(2) { float4 ambient; };
float4 psMain(float3 normal : TEXCOORD0, float2 uv : TEXCOORD1) : SV_Target0 {
    float lambert = max(dot(normalize(normal), lightAndEncode.xyz), 0);
    float3 color = baseColorTexture.Sample(baseColorSampler, uv).rgb * baseColorFactor.rgb * (lambert + ambient.x);
    if (lightAndEncode.w == 1) color = encodeSrgb(color);
    else if (lightAndEncode.w == 2) color = saturate(color);
    return float4(color, 1);
}
