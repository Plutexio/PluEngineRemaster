//
// Created by Plutex on 11/25/26.
//

#ifndef PLUENGINE_COREVK_H
#define PLUENGINE_COREVK_H

#if defined(__INTELLISENSE__) || !defined(USE_CPP20_MODULES)
#include <vulkan/vulkan.h>
#else
import vulkan_hpp
#endif

#include <vk_mem_alloc.h>

#include <atomic>
#include <mutex>

namespace Plu
{
    class TextureView;
    static constexpr UInt32 FramesInFlight = 2;
    static constexpr UInt64 kFrameAcquireTimeoutNs = 100'000'000;

    struct PluVkThreadCommandPool
    {
        VkCommandPool Pool = VK_NULL_HANDLE;
        VkFence Fence = VK_NULL_HANDLE;
    };

    struct PluVkWindowContext
    {
        VkSurfaceKHR Surface;
        VkSwapchainKHR Swapchain;
        VkExtent2D Extent;
        DynamicArray<VkImage> Images;
        DynamicArray<TUsePointer<TextureView>> Views;
        StaticArray<VkSemaphore, FramesInFlight> ImageAvailableSemaphores;
        DynamicArray<VkSemaphore> RenderFinishedSemaphores;
    };

    struct PluVkContext
    {
        VkInstance Instance;
        VkDebugUtilsMessengerEXT DebugMessenger = VK_NULL_HANDLE;
        HashMap<UInt32, PluVkWindowContext> WindowContexts; //Per window ID
        VkPipelineLayout PipelineLayout;
        VkDescriptorSetLayout ImGuiTextureSetLayout = VK_NULL_HANDLE; // One sampled image, as ImGui binds textures
        VkPipelineLayout DepthPreviewPipelineLayout = VK_NULL_HANDLE;
        VkPhysicalDevice PhysicalDevice;
        VkDevice LogicalDevice;
        VkQueue GraphicsQueue;
        VkCommandPool CommandPool;
        VkDescriptorPool DescriptorPool;
        VmaAllocator Allocator;
        VkPhysicalDeviceProperties PhysicalDeviceProperties;
        VkFormat DepthFormat = VK_FORMAT_UNDEFINED;

        UInt32 GraphicsQueueIdx;

        std::mutex QueueMutex;

        std::mutex ThreadCommandPoolsMutex;
        DynamicArray<PluVkThreadCommandPool> ThreadCommandPools;
        std::atomic<UInt32> ThreadCommandPoolsGeneration = 0;
    };
}


#endif //PLUENGINE_COREVK_H
