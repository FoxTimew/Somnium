// Pixel-aligned quads with a linear coverage atlas and premultiplied output.
// Integer texel selection makes nearest sampling deterministic at fractional scales.
cbuffer VertexData : register(b0, space1) { float4 rect; float4 extent; };
cbuffer FragmentData : register(b0, space3) { float4 drawRect; float4 texelRect; float4 tint; float4 atlasExtent; };
Texture2D<float> coverage : register(t0, space2);
SamplerState nearestSampler : register(s0, space2);
float4 vsMain(uint id : SV_VertexID) : SV_Position {
    const float2 corners[6] = {float2(0,0), float2(0,1), float2(1,1), float2(0,0), float2(1,1), float2(1,0)};
    float2 pixel = rect.xy + corners[id] * rect.zw;
    return float4(pixel.x * 2 / extent.x - 1, 1 - pixel.y * 2 / extent.y, 0, 1);
}
float4 psMain(float4 position : SV_Position) : SV_Target0 {
    uint2 local = uint2(position.xy) - uint2(drawRect.xy);
    uint2 texel = uint2(texelRect.xy) + ((2 * local + 1) * uint2(texelRect.zw)) / (2 * uint2(drawRect.zw));
    float alpha = tint.a * coverage.SampleLevel(nearestSampler, (float2(texel) + 0.5) / atlasExtent.xy, 0);
    return float4(tint.rgb * alpha, alpha);
}
