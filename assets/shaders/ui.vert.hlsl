// Projects one static unit quad to integer framebuffer rectangles.
// Atlas coordinates address native glyph pixels; only ordinary images may be stretched.
#include "conventions.hlsli"
cbuffer Quad : SOMNIUM_UNIFORM(0) {
    float4 destination;
    float4 source;
    float4 dimensions;
};
struct Output {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};
Output vsMain(float2 corner : TEXCOORD0) {
    Output result;
    float2 pixel = destination.xy + corner * destination.zw;
    result.position = float4(pixel / dimensions.xy * float2(2, -2) + float2(-1, 1), 0, 1);
    result.uv = (source.xy + corner * source.zw) / dimensions.zw;
    return result;
}
