import Core;


struct PushConstants
{
    float4x4 ModelMatrix;
    ShaderFrameData* FrameData;
}

struct VSOut
{
    float4 Pos: SV_Position;
}

[shader("vertex")]
VSOut main(VSInput input, int vertexId : SV_VulkanVertexID, uniform PushConstants frameData)
{
    VSOut out;
    out.Pos = mul(frameData.FrameData.ProjectionMatrix, mul(frameData.FrameData.ViewMatrix, mul(frameData.ModelMatrix, float4(input.Pos, 1.0))));
    return out;
}

[shader("fragment")]
float4 main(VSOut in, uniform PushConstants frameData)
{
    return float4(1, 0, 0.7, 1.0);
}
