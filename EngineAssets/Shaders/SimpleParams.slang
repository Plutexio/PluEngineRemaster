struct VSInput
{
    float3 Pos;
    float3 Normal;
    float2 UV;
    float3 Color;
    float3 Tangent;
}

struct ShaderFrameData
{
    float4x4 ProjectionMatrix;
    float4x4 ViewMatrix;
    uint64_t Time;
    float TimeF;
}

struct ShaderParams
{
    float3 Color;
    float Intensity;
    bool ShowColor;
    uint TextureIdx;
}

struct PushConstants
{
    float4x4 ModelMatrix;
    ShaderFrameData* FrameData;
    ShaderParams* Params;
}

[[vk_binding(0,0)]] Sampler2D Textures[];

struct VSOut
{
    float4 Pos: SV_Position;
    float3 Color;
    float2 UV;
}

[shader("vertex")]
VSOut main(VSInput input, int vertexId : SV_VulkanVertexID, uniform PushConstants frameData)
{
    VSOut out;
    out.Pos = mul(frameData.FrameData.ProjectionMatrix, mul(frameData.FrameData.ViewMatrix, mul(frameData.ModelMatrix, float4(input.Pos, 1.0))));
    out.Color = input.Color;
    out.UV = input.UV;
    return out;
}

[shader("fragment")]
float4 main(VSOut in, uniform PushConstants frameData)
{
    if (!frameData.Params)
    {
        return float4(0.4,0.4,0.4,1);
    }
    if (frameData.Params.ShowColor)
    {
        return frameData.Params.Intensity * float4(frameData.Params.Color, 1.0);
    } else {
        return Textures[frameData.Params.TextureIdx].Sample(in.UV) * frameData.Params.Intensity;
    }
}
