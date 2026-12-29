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
    bool UseTexture;
    Sampler2D.Handle ColorTexture;
    Sampler2D.Handle DirLightShadowMap;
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
    float2 UV;
}

[[vk_push_constant]] PushConstants ShaderInfo;

[shader("vertex")]
VSOut main(VSInput input, int vertexId : SV_VulkanVertexID)
{
    VSOut out;
    out.Pos = mul(ShaderInfo.FrameData.ProjectionMatrix, mul(ShaderInfo.FrameData.ViewMatrix, mul(ShaderInfo.ModelMatrix, float4(input.Pos, 1.0))));
    out.Normal = normalize(mul((float3x3)ShaderInfo.ModelMatrix, input.Normal));
    out.UV = input.UV;
    return out;
}

[shader("fragment")]
float4 main(VSOut in)
{
    float3 color;
    if (ShaderInfo.Params.UseTexture)
    {
        color = ShaderInfo.Params.ColorTexture.Sample(in.UV).xyz;
    } else {
        color = ShaderInfo.Params.Color;
    }
    float dot = dot(in.Normal, -ShaderInfo.FrameData.DirLightDirection);
    dot = clamp(dot, 0, 1);
    float3 colorF = lerp(color * ShaderInfo.Params.ShadowColorMultiplier, color, dot);
    return float4(colorF, 1.0f);
}
