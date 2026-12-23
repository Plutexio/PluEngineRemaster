struct VSInput
{
    float3 Pos;
    float3 Normal;
}

struct ShaderFrameData
{
    float4x4 ProjectionMatrix;
    float4x4 ViewMatrix;
    uint64_t Time;
    float TimeF;
}

struct PushConstants
{
    float4x4 ModelMatrix;
    ShaderFrameData* FrameData;
}

[[vk_binding(0,0)]] Sampler2D Textures[];

struct VSOut
{
    float4 Pos: SV_Position;
    float3 Normal;
}

[shader("vertex")]
VSOut main(VSInput input, int vertexId : SV_VulkanVertexID, uniform PushConstants frameData)
{
    VSOut out;
    out.Pos = mul(frameData.FrameData.ProjectionMatrix, mul(frameData.FrameData.ViewMatrix, mul(frameData.ModelMatrix, float4(input.Pos, 1.0))));
    out.Normal = normalize(mul((float3x3)frameData.ModelMatrix, input.Normal));
    return out;
}

[shader("fragment")]
float4 main(VSOut in, uniform PushConstants frameData)
{
    return float4(normalize(in.Normal) * 0.5 + 0.5, 1.0);
}
