// Draws a depth image into an ImGui window with [Range.x, Range.y] stretched to black..white.
// Loaded as SpecialShader::DepthPreview: unlike material shaders it has no vertex input and gets its
// own pipeline layout (VulkanGraphicsController::CreateDepthPreviewPipelineLayout), so the push
// constants and the binding below must match it.

struct DepthPreviewConstants
{
    float4 Rect;  // Clip space: min xy, max xy
    float2 Range; // Depth shown as black, depth shown as white
};

[[vk::push_constant]] ConstantBuffer<DepthPreviewConstants> gConstants;
[[vk::binding(0, 0)]] Texture2D<float> gDepth;

struct VertexOutput
{
    float4 Position : SV_Position;
    float2 UV : TEXCOORD0;
};

[shader("vertex")]
VertexOutput main(uint vertexID : SV_VulkanVertexID)
{
    const float2 uv = float2(vertexID & 1, vertexID >> 1);
    VertexOutput output;
    output.Position = float4(lerp(gConstants.Rect.xy, gConstants.Rect.zw, uv), 0.0, 1.0);
    output.UV = uv;
    return output;
}

[shader("fragment")]
float4 main(VertexOutput input) : SV_Target
{
    uint2 size;
    gDepth.GetDimensions(size.x, size.y);
    const uint2 texel = min(uint2(input.UV * float2(size)), size - 1);
    const float depth = gDepth.Load(int3(texel, 0));
    const float span = max(gConstants.Range.y - gConstants.Range.x, 1e-7);
    const float shade = saturate((depth - gConstants.Range.x) / span);
    return float4(shade.xxx, 1.0);
}
