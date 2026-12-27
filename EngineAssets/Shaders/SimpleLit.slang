import Bindless;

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
    Sampler2D.Handle ColorTexture;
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

[[vk_push_constant]] PushConstants ShaderInfo;

[shader("vertex")]
VSOut main(VSInput input, int vertexId : SV_VulkanVertexID)
{
    VSOut out;
    out.Pos = mul(ShaderInfo.FrameData.ProjectionMatrix, mul(ShaderInfo.FrameData.ViewMatrix, mul(ShaderInfo.ModelMatrix, float4(input.Pos, 1.0))));
    out.Normal = normalize(mul((float3x3)ShaderInfo.ModelMatrix, input.Normal));
    return out;
}

[shader("fragment")]
float4 main(VSOut in)
{
    float dot = dot(in.Normal, -ShaderInfo.FrameData.DirLightDirection);
    dot = clamp(dot, 0, 1);
    float3 color = lerp(ShaderInfo.Params.Color * ShaderInfo.Params.ShadowColorMultiplier, ShaderInfo.Params.Color, dot);
    return float4(color, 1.0f);
}
