#include "PluEngine/Vulkan/ImGui/VulkanImGuiRendererBackend.h"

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
    CreateTextureSetLayout();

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

void Plu::VulkanImGuiRendererBackend::CreateTextureSetLayout()
{
    VkDescriptorBindingFlags bindingFlags = VK_DESCRIPTOR_BINDING_VARIABLE_DESCRIPTOR_COUNT_BIT;

    VkDescriptorSetLayoutBindingFlagsCreateInfo flagsInfo{};
    flagsInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO;
    flagsInfo.bindingCount = 1;
    flagsInfo.pBindingFlags = &bindingFlags;

    VkDescriptorSetLayoutBinding binding{};
    binding.binding = 0;
    binding.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    binding.descriptorCount = 1;
    binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    VkDescriptorSetLayoutCreateInfo layoutCreateInfo{};
    layoutCreateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    //layoutCreateInfo.pNext = &flagsInfo;
    layoutCreateInfo.bindingCount = 1;
    layoutCreateInfo.pBindings = &binding;
    vkCreateDescriptorSetLayout(mContext->LogicalDevice, &layoutCreateInfo, nullptr, &mDescriptorSetLayout);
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
    descriptorSetAllocateInfo.pSetLayouts = &mDescriptorSetLayout;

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
    PLU_CORE_INFO("VkImGuiBackend TextureID Allocated");
    return reinterpret_cast<ImTextureID>(set);
}

void Plu::VulkanImGuiRendererBackend::DestroyTextureForImGui(VkImageView view)
{
    vkFreeDescriptorSets(mContext->LogicalDevice, mSharedDescriptorPool, 1, &mTextureIDCache[view]);
    mTextureIDCache.Remove(view);
}
