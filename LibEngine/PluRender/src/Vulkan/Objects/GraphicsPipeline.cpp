//
// Created by Plutex on 12/15/26.
//

#include "PluEngine/Vulkan/Objects/GraphicsPipeline.h"

#include "PluEngine/AssetTypes/ShaderInfo/ShaderInfo.h"
#include "PluEngine/Vulkan/VulkanShader.h"
#include "PluEngine/Vulkan/Buffers/VertexBuffer.h"

Plu::GraphicsPipeline::~GraphicsPipeline()
{
    if (mPipeline && mVkContext) {
        vkDestroyPipeline(mVkContext->LogicalDevice, mPipeline, nullptr);
    }
}

void Plu::GraphicsPipeline::Init(GraphicsPipelineState *graphicsPipelineState, PluVkContext *vkContext)
{
    mVkContext = vkContext;

    const bool isDepthPreview = graphicsPipelineState->Shader->PipelineKind == GraphicsPipelineKind::DepthPreview;
    const bool hasColor = graphicsPipelineState->ColorFormat != VK_FORMAT_UNDEFINED;
    const bool hasDepth = graphicsPipelineState->DepthFormat != VK_FORMAT_UNDEFINED;

    DynamicArray<VkPipelineShaderStageCreateInfo> shaderStages;
    shaderStages.PushBack({
        .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
        .stage = VK_SHADER_STAGE_VERTEX_BIT,
        .module = *graphicsPipelineState->Shader->GetVulkanShader(), .pName = "main"
    });
    if (hasColor) {
        shaderStages.PushBack({
            .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
            .stage = VK_SHADER_STAGE_FRAGMENT_BIT,
            .module = *graphicsPipelineState->Shader->GetVulkanShader(), .pName = "main"
        });
    }

    const bool hasShadersToLink = !shaderStages.IsEmpty();
    if (!hasShadersToLink) return;

    DynamicArray<VkDynamicState> dynamicStates = {
        VK_DYNAMIC_STATE_VIEWPORT,
        VK_DYNAMIC_STATE_SCISSOR
    };
    VkPipelineDynamicStateCreateInfo dynamicStateCreateInfo{};
    dynamicStateCreateInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamicStateCreateInfo.dynamicStateCount = dynamicStates.Size();
    dynamicStateCreateInfo.pDynamicStates = dynamicStates.Data();

    auto bindingDescription = GetBindingDescriptionForVertex();
    auto attributeDescriptions = GetAttributeDescriptionsForVertex();

    VkPipelineVertexInputStateCreateInfo vertexInputStateCreateInfo{};
    vertexInputStateCreateInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertexInputStateCreateInfo.vertexBindingDescriptionCount = 1;
    vertexInputStateCreateInfo.pVertexBindingDescriptions = &bindingDescription;
    vertexInputStateCreateInfo.vertexAttributeDescriptionCount = static_cast<UInt32>(attributeDescriptions.Size());
    vertexInputStateCreateInfo.pVertexAttributeDescriptions = attributeDescriptions.Data();
    if (isDepthPreview) {
        vertexInputStateCreateInfo.vertexBindingDescriptionCount = 0;
        vertexInputStateCreateInfo.vertexAttributeDescriptionCount = 0;
    }

    VkPipelineInputAssemblyStateCreateInfo inputAssemblyCreateInfo{};
    inputAssemblyCreateInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    inputAssemblyCreateInfo.topology = isDepthPreview ? VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    inputAssemblyCreateInfo.primitiveRestartEnable = VK_FALSE;

    VkPipelineViewportStateCreateInfo viewportStateCreateInfo{};
    viewportStateCreateInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewportStateCreateInfo.viewportCount = 1;
    viewportStateCreateInfo.scissorCount = 1;

    VkPipelineRasterizationStateCreateInfo rasterizationStateCreateInfo{};
    rasterizationStateCreateInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rasterizationStateCreateInfo.depthClampEnable = VK_FALSE;
    rasterizationStateCreateInfo.rasterizerDiscardEnable = VK_FALSE;
    rasterizationStateCreateInfo.polygonMode = VK_POLYGON_MODE_FILL;
    rasterizationStateCreateInfo.cullMode = VK_CULL_MODE_NONE; //TODO
    rasterizationStateCreateInfo.frontFace = VK_FRONT_FACE_CLOCKWISE;
    rasterizationStateCreateInfo.depthBiasEnable = VK_FALSE;
    rasterizationStateCreateInfo.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo multisampleStateCreateInfo{};
    multisampleStateCreateInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisampleStateCreateInfo.sampleShadingEnable = VK_FALSE;
    multisampleStateCreateInfo.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineColorBlendAttachmentState colorBlendAttachmentState{};
    colorBlendAttachmentState.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    colorBlendAttachmentState.blendEnable = VK_FALSE;

    VkPipelineColorBlendStateCreateInfo colorBlendingCreateInfo{};
    colorBlendingCreateInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    colorBlendingCreateInfo.logicOpEnable = VK_FALSE;
    colorBlendingCreateInfo.attachmentCount = hasColor ? 1 : 0;
    colorBlendingCreateInfo.pAttachments = &colorBlendAttachmentState;

    VkPipelineRenderingCreateInfo renderingCreateInfo{};
    renderingCreateInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
    renderingCreateInfo.colorAttachmentCount = hasColor ? 1 : 0;
    renderingCreateInfo.pColorAttachmentFormats = hasColor ? &graphicsPipelineState->ColorFormat : nullptr;
    renderingCreateInfo.depthAttachmentFormat = graphicsPipelineState->DepthFormat;

    VkPipelineDepthStencilStateCreateInfo depthStencilState{};
    depthStencilState.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depthStencilState.depthTestEnable = hasDepth;
    depthStencilState.depthWriteEnable = hasDepth;
    depthStencilState.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;

    VkGraphicsPipelineCreateInfo pipelineCreateInfo{};
    pipelineCreateInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipelineCreateInfo.stageCount = shaderStages.Size();
    pipelineCreateInfo.pStages = shaderStages.Data();

    pipelineCreateInfo.pVertexInputState = &vertexInputStateCreateInfo;
    pipelineCreateInfo.pInputAssemblyState = &inputAssemblyCreateInfo;
    pipelineCreateInfo.pViewportState = &viewportStateCreateInfo;
    pipelineCreateInfo.pRasterizationState = &rasterizationStateCreateInfo;
    pipelineCreateInfo.pMultisampleState = &multisampleStateCreateInfo;
    pipelineCreateInfo.pDepthStencilState = &depthStencilState;
    pipelineCreateInfo.pColorBlendState = &colorBlendingCreateInfo;
    pipelineCreateInfo.pDynamicState = &dynamicStateCreateInfo;
    pipelineCreateInfo.layout = isDepthPreview ? mVkContext->DepthPreviewPipelineLayout : mVkContext->PipelineLayout;

    pipelineCreateInfo.pNext = &renderingCreateInfo;
    pipelineCreateInfo.renderPass = VK_NULL_HANDLE;


    VkResult res = VK_NOT_READY;
    res = vkCreateGraphicsPipelines(mVkContext->LogicalDevice, VK_NULL_HANDLE, 1, &pipelineCreateInfo, nullptr, &mPipeline);
    if (res != VK_SUCCESS) {
        throw std::runtime_error("GraphicsPipeline creation");
    }
}

VkPipeline Plu::GraphicsPipeline::GetPipeline()
{
    return mPipeline;
}
