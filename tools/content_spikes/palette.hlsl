// Exercises dense SDL vertex uniform slots and four integer joint indices.
// Matrices are column-major, multiplied by column vectors, as in ADR-0002.
cbuffer Frame : register(b0, space1) { float4x4 viewProjection; };
cbuffer Draw : register(b1, space1) { float4x4 world; float4 tint; };
cbuffer Skin : register(b2, space1) { float4x4 joints[64]; };
struct Input {
    float3 position : TEXCOORD0;
    uint4 indices : TEXCOORD1;
    float4 weights : TEXCOORD2;
};
struct Output { float4 position : SV_Position; float4 color : TEXCOORD0; };
Output vsMain(Input input) {
    float4 p = float4(input.position, 1);
    float4 skinned = mul(joints[input.indices.x], p) * input.weights.x
        + mul(joints[input.indices.y], p) * input.weights.y
        + mul(joints[input.indices.z], p) * input.weights.z
        + mul(joints[input.indices.w], p) * input.weights.w;
    Output output;
    output.position = mul(viewProjection, mul(world, skinned));
    output.color = tint;
    return output;
}
float4 psMain(Output input) : SV_Target0 { return input.color; }
