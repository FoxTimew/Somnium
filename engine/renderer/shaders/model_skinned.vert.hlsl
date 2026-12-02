// Applies four weighted affine joints before the entity transform.
// Three transferred rows reconstruct the affine matrix; normals use its inverse transpose.
#include "conventions.hlsli"
cbuffer Frame : SOMNIUM_UNIFORM(0) {
    column_major float4x4 view;
    column_major float4x4 projection;
};
cbuffer Object : SOMNIUM_UNIFORM(1) {
    column_major float4x4 world;
    column_major float4x4 normalWorld;
};
struct Joint { float4 row0; float4 row1; float4 row2; };
cbuffer Skin : SOMNIUM_UNIFORM(2) { Joint palette[SOMNIUM_SKIN_JOINTS]; };
struct Input {
    float3 position : TEXCOORD0;
    float3 normal : TEXCOORD1;
    float2 uv : TEXCOORD2;
    uint4 joints : TEXCOORD3;
    float4 weights : TEXCOORD4;
};
struct Output { float4 position : SV_Position; float3 normal : TEXCOORD0; float2 uv : TEXCOORD1; };
Output vsMain(Input input) {
    float4 r0 = 0, r1 = 0, r2 = 0;
    [unroll] for (uint i = 0; i < 4; ++i) {
        Joint joint = palette[input.joints[i]];
        r0 += input.weights[i] * joint.row0;
        r1 += input.weights[i] * joint.row1;
        r2 += input.weights[i] * joint.row2;
    }
    float4x4 skin = float4x4(r0, r1, r2, float4(0, 0, 0, 1));
    float3 c0 = cross(r1.xyz, r2.xyz);
    float3 c1 = cross(r2.xyz, r0.xyz);
    float3 c2 = cross(r0.xyz, r1.xyz);
    float determinant = dot(r0.xyz, c0);
    float3 normal = input.normal;
    if (abs(determinant) > SOMNIUM_SKIN_NORMAL_EPSILON)
        normal = mul(float3x3(c0, c1, c2), input.normal) / determinant;
    Output output;
    output.position = mul(projection, mul(view, mul(world, mul(skin, float4(input.position, 1)))));
    output.normal = mul(normalWorld, float4(normal, 0)).xyz;
    output.uv = input.uv;
    return output;
}
