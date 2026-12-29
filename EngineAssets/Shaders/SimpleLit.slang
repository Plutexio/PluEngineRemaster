import Bindless;
import Core;


struct ShaderParams
{
    float3 Color;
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
    float4 FragPosLightSpace;
    float4 FragPos;
    float3 Normal;
    float2 UV;
}

[[vk_push_constant]] PushConstants ShaderInfo;

[shader("vertex")]
VSOut main(VSInput input, int vertexId : SV_VulkanVertexID)
{
    VSOut out;
    out.FragPos = mul(ShaderInfo.ModelMatrix, float4(input.Pos, 1.0));
    out.Pos = mul(ShaderInfo.FrameData.ProjectionMatrix, mul(ShaderInfo.FrameData.ViewMatrix, out.FragPos));
    out.FragPosLightSpace = mul(ShaderInfo.FrameData.DirLightMatrix, out.FragPos);
    out.Normal = normalize(mul((float3x3)ShaderInfo.ModelMatrix, input.Normal));
    out.UV = input.UV;
    return out;
}

float CalculateShadow(float4 fragSpaceLightPos)
{
    float3 projCoords = fragSpaceLightPos.xyz / fragSpaceLightPos.w;
    projCoords = projCoords * 0.5 + 0.5;
    float closestDepth = ShaderInfo.Params.DirLightShadowMap.Sample(projCoords.xy).r; 
    float currentDepth = projCoords.z;
    float shadow = currentDepth > closestDepth  ? 1.0 : 0.0;

    return shadow;
}

[shader("fragment")]
float4 main(VSOut in)
{
    float3 lightColor = float3(1.0f);
    float3 color;
    if (ShaderInfo.Params.UseTexture)
    {
        color = ShaderInfo.Params.ColorTexture.Sample(in.UV).xyz;
    } else {
        color = ShaderInfo.Params.Color;
    }

    float diff = dot(in.Normal, -ShaderInfo.FrameData.DirLightDirection);
    diff = clamp(diff, 0, 1);
    float3 colorDiffuse = lightColor * diff;

    float3 colorAmbient = color * 0.15;

    float3 viewDir = normalize(ShaderInfo.FrameData.CameraLocation - in.FragPos.xyz);
    float spec = 0.0;
    float3 halfwayDir = normalize(ShaderInfo.FrameData.DirLightDirection + viewDir);  
    spec = pow(max(dot(in.Normal, halfwayDir), 0.0), 64.0);
    float3 colorSpecular = spec * lightColor; 

    float shadow = CalculateShadow(in.FragPosLightSpace);
    float3 colorF = (colorAmbient + (1.0 - shadow) * (colorDiffuse + colorSpecular)) * color;
    return float4(colorF, 1.0f);
}
