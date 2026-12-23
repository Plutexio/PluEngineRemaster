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
    bool HasDirLight;
    float3 DirLightDirection;
    float3 DirLightColor;
}

struct ShaderParams
{
    float3 Color;
    float ShadowColorMultiplier;
}

struct PushConstants
{
    float4x4 ModelMatrix;
    ShaderFrameData* FrameData;
    ShaderParams* Params;
}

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
    float dot = dot(in.Normal, -frameData.FrameData.DirLightDirection);
    dot = clamp(dot, 0, 1);
    float3 color = lerp(frameData.Params.Color * frameData.Params.ShadowColorMultiplier, frameData.Params.Color, dot);
    return float4(color, 1.0f);
}
