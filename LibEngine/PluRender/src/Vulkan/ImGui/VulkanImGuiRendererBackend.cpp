#include "PluEngine/Vulkan/ImGui/VulkanImGuiRendererBackend.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "imgui.h"
#include "imgui_impl_vulkan.h"

#include "PluBase/Log.h"
#include "PluEngine/Platform/Window.h"
#include "PluEngine/Timer.h"
#include "PluEngine/Core/Objects/EngineObjectManager.h"
#include "PluEngine/Vulkan/Images/TextureSampler.h"
#include "PluEngine/Vulkan/Utils/SingleTimCommands.h"
#include "PluEngine/Vulkan/VulkanGraphicsController.h"

namespace
{
    constexpr UInt32 kMaxSampledImages = 512;
    constexpr UInt32 kSamplersPerImGuiContext = 2;
    constexpr UInt32 kMinSwapchainImagesRequiredByImGui = 2;

    // Copied by ImGui into the draw list, so plain data only.
    struct DepthPreviewDraw
    {
        VkPipeline Pipeline;
        VkPipelineLayout PipelineLayout;
        VkDescriptorSet DepthImage;
        ImVec2 Min;
        ImVec2 Max;
        ImVec2 Range;
    };

    void RecordDepthPreview(const ImDrawList*, const ImDrawCmd* command)
    {
        const DepthPreviewDraw& draw = *static_cast<const DepthPreviewDraw*>(command->UserCallbackData);
        const ImDrawData& drawData = *ImGui::GetDrawData();
        const auto* renderState = static_cast<const ImGui_ImplVulkan_RenderState*>(ImGui::GetPlatformIO().Renderer_RenderState);

        const ImVec2 origin = drawData.DisplayPos;
        const ImVec2 scale = drawData.FramebufferScale;
        const float clipMinX = std::max(0.0f, (command->ClipRect.x - origin.x) * scale.x);
        const float clipMinY = std::max(0.0f, (command->ClipRect.y - origin.y) * scale.y);
        const float clipMaxX = std::min(drawData.DisplaySize.x * scale.x, (command->ClipRect.z - origin.x) * scale.x);
        const float clipMaxY = std::min(drawData.DisplaySize.y * scale.y, (command->ClipRect.w - origin.y) * scale.y);
        if (clipMaxX <= clipMinX || clipMaxY <= clipMinY) return;
        const VkRect2D scissor{
            .offset = {static_cast<Int32>(clipMinX), static_cast<Int32>(clipMinY)},
            .extent = {static_cast<UInt32>(clipMaxX - clipMinX), static_cast<UInt32>(clipMaxY - clipMinY)}
        };

        const auto toClipSpace = [&](const ImVec2& position) {
            return Vec2((position.x - origin.x) / drawData.DisplaySize.x, (position.y - origin.y) / drawData.DisplaySize.y) * 2.0f - 1.0f;
        };
        const Plu::VulkanImGuiRendererBackend::DepthPreviewConstants constants{
            .Rect = Vec4(toClipSpace(draw.Min), toClipSpace(draw.Max)),
            .Range = Vec2(draw.Range.x, draw.Range.y)
        };

        VkCommandBuffer commandBuffer = renderState->CommandBuffer;
        vkCmdSetScissor(commandBuffer, 0, 1, &scissor);
        vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, draw.Pipeline);
        vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, draw.PipelineLayout, 0, 1, &draw.DepthImage, 0, nullptr);
        vkCmdPushConstants(commandBuffer, draw.PipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(constants), &constants);
        vkCmdDraw(commandBuffer, 4, 1, 0, 0);
    }

    void LogImGuiVulkanError(VkResult result)
    {
        if (result == VK_SUCCESS) return;
        PLU_CORE_ERROR("ImGui Vulkan backend error: VkResult {}", static_cast<int>(result));
    }
}

Plu::VulkanImGuiRendererBackend::VulkanImGuiRendererBackend(PluVkContext* context, VkFormat format)
    : mContext(context), mFormat(format)
{
    CreateSharedDescriptorPool();

    ThreadObjectCreationContext ctx(GetMainThreadId());
    ThreadCreationLock lock(ctx);
}

Plu::VulkanImGuiRendererBackend::~VulkanImGuiRendererBackend()
{
    WaitDeviceIdle(mContext);
    vkDestroyDescriptorPool(mContext->LogicalDevice, mSharedDescriptorPool, nullptr);
}

void Plu::VulkanImGuiRendererBackend::CreateSharedDescriptorPool()
{
    PLU_PROFILE_SCOPE("VulkanImGuiRendererBackend::CreateSharedDescriptorPool");
    constexpr UInt32 maxSamplers = kMaxImGuiContextsPerSession * kSamplersPerImGuiContext;
    const VkDescriptorPoolSize poolSizes[] = {
        {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, kMaxSampledImages},
        {VK_DESCRIPTOR_TYPE_SAMPLER, maxSamplers}
    };

    VkDescriptorPoolCreateInfo poolCreateInfo{};
    poolCreateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolCreateInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    poolCreateInfo.maxSets = kMaxSampledImages + maxSamplers;
    poolCreateInfo.poolSizeCount = static_cast<UInt32>(std::size(poolSizes));
    poolCreateInfo.pPoolSizes = poolSizes;

    if (vkCreateDescriptorPool(mContext->LogicalDevice, &poolCreateInfo, nullptr, &mSharedDescriptorPool) != VK_SUCCESS) {
        throw std::runtime_error("ImGui descriptor pool creation");
    }
}

bool Plu::VulkanImGuiRendererBackend::InitForWindow(const TUsePointer<IWindow>& window)
{
    PLU_PROFILE_SCOPE("VulkanImGuiRendererBackend::InitForWindow");
    if (mContextsCreatedThisSession >= kMaxImGuiContextsPerSession) {
        PLU_CORE_ERROR("No ImGui descriptors left for window {}", window->GetWindowID());
        return false;
    }

    ImGui_ImplVulkan_InitInfo initInfo{};
    initInfo.ApiVersion = VK_API_VERSION_1_3;
    initInfo.Instance = mContext->Instance;
    initInfo.PhysicalDevice = mContext->PhysicalDevice;
    initInfo.Device = mContext->LogicalDevice;
    initInfo.QueueFamily = mContext->GraphicsQueueIdx;
    initInfo.Queue = mContext->GraphicsQueue;
    initInfo.DescriptorPool = mSharedDescriptorPool;
    initInfo.MinImageCount = kMinSwapchainImagesRequiredByImGui;
    initInfo.ImageCount = FramesInFlight;
    initInfo.UseDynamicRendering = true;
    initInfo.PipelineInfoMain.PipelineRenderingCreateInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO_KHR;
    initInfo.PipelineInfoMain.PipelineRenderingCreateInfo.colorAttachmentCount = 1;
    initInfo.PipelineInfoMain.PipelineRenderingCreateInfo.pColorAttachmentFormats = &mFormat;
    initInfo.CheckVkResultFn = LogImGuiVulkanError;

    if (!ImGui_ImplVulkan_Init(&initInfo)) return false;
    mContextsCreatedThisSession++;
    return true;
}

void Plu::VulkanImGuiRendererBackend::NewFrame()
{
    ImGui_ImplVulkan_NewFrame();
}

void Plu::VulkanImGuiRendererBackend::SubmitDrawData(UInt32 windowID, ImGuiContext* context)
{
    mContextsWithUndrawnData[windowID] = context;
}

void Plu::VulkanImGuiRendererBackend::DiscardDrawData(UInt32 windowID)
{
    mContextsWithUndrawnData.Remove(windowID);
}

void Plu::VulkanImGuiRendererBackend::ShutdownForWindow(UInt32 windowID)
{
    DiscardDrawData(windowID);
    WaitDeviceIdle(mContext);
    ImGui_ImplVulkan_Shutdown();
}

bool Plu::VulkanImGuiRendererBackend::WillDestroyTextures(const ImDrawData& drawData)
{
    if (!drawData.Textures) return false;
    for (const ImTextureData* texture : *drawData.Textures) {
        const bool countdownElapsed = texture->UnusedFrames >= static_cast<int>(FramesInFlight);
        if (texture->Status == ImTextureStatus_WantDestroy && countdownElapsed) return true;
    }
    return false;
}

void Plu::VulkanImGuiRendererBackend::RecordWindow(UInt32 windowID, VkCommandBuffer commandBuffer)
{
    PLU_PROFILE_SCOPE("VulkanImGuiRendererBackend::RecordWindow");
    ImGuiContext** submittedContext = mContextsWithUndrawnData.Find(windowID);
    if (!submittedContext) return;

    ImGuiContext* previousContext = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(*submittedContext);
    ImDrawData* drawData = ImGui::GetDrawData();
    {
        std::lock_guard queueGuard(mContext->QueueMutex);
        if (WillDestroyTextures(*drawData)) vkDeviceWaitIdle(mContext->LogicalDevice);
        ImGui_ImplVulkan_RenderDrawData(drawData, commandBuffer);
    }
    ImGui::SetCurrentContext(previousContext);

    DiscardDrawData(windowID);
}

ImTextureID Plu::VulkanImGuiRendererBackend::CreateTextureForImGui(VkImageView view)
{
    if (mTextureIDCache.Contains(view)) {
        return reinterpret_cast<ImTextureID>(mTextureIDCache[view]);
    }

    VkDescriptorSetAllocateInfo descriptorSetAllocateInfo{};
    descriptorSetAllocateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    descriptorSetAllocateInfo.descriptorPool = mSharedDescriptorPool;
    descriptorSetAllocateInfo.descriptorSetCount = 1;
    descriptorSetAllocateInfo.pSetLayouts = &mContext->ImGuiTextureSetLayout;

    VkDescriptorSet set;
    vkAllocateDescriptorSets(mContext->LogicalDevice, &descriptorSetAllocateInfo, &set);

    DynamicArray<VkDescriptorImageInfo> imageInfos;
    imageInfos.PushBack({nullptr, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL});
    VkWriteDescriptorSet setWrite{};
    setWrite.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    setWrite.dstSet = set;
    setWrite.dstBinding = 0;
    setWrite.descriptorCount = 1;
    setWrite.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    setWrite.pImageInfo = imageInfos.Data();
    vkUpdateDescriptorSets(mContext->LogicalDevice, 1, &setWrite, 0, nullptr);
    mTextureIDCache.Insert(view, set);
    return reinterpret_cast<ImTextureID>(set);
}

void Plu::VulkanImGuiRendererBackend::DestroyTextureForImGui(VkImageView view)
{
    if (!mTextureIDCache.Contains(view)) return;
    vkFreeDescriptorSets(mContext->LogicalDevice, mSharedDescriptorPool, 1, &mTextureIDCache[view]);
    mTextureIDCache.Remove(view);
}

void Plu::VulkanImGuiRendererBackend::DrawDepthImage(ImDrawList* drawList, VkPipeline depthPreviewPipeline, VkImageView view, const Vec2& min, const Vec2& max, const Vec2& range)
{
    DepthPreviewDraw draw{
        .Pipeline = depthPreviewPipeline,
        .PipelineLayout = mContext->DepthPreviewPipelineLayout,
        .DepthImage = reinterpret_cast<VkDescriptorSet>(CreateTextureForImGui(view)),
        .Min = ImVec2(min.x, min.y),
        .Max = ImVec2(max.x, max.y),
        .Range = ImVec2(range.x, range.y)
    };
    drawList->AddCallback(RecordDepthPreview, &draw, sizeof(draw));
    drawList->AddCallback(ImGui::GetPlatformIO().DrawCallback_ResetRenderState, nullptr);
}
