module Core;

public struct VSInput
{
    public float3 Pos;
    public float3 Normal;
    public float2 UV;
    public float3 Color;
    public float3 Tangent;
}

public struct ShaderFrameData
{
    public float4x4 ProjectionMatrix;
    public float4x4 ViewMatrix;
    public float3 CameraLocation;
    public uint64_t Time;
    public float TimeF;
    public bool HasDirLight;
    public float3 DirLightDirection;
    public float3 DirLightColor;
    public float4x4 DirLightMatrix;
}