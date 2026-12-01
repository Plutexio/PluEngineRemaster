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

namespace Plu
{
    static constexpr UInt32 FramesInFlight = 2;

    struct PluVkContext
    {
        VkInstance Instance;
        //Per window ID
        HashMap<UInt32, VkSurfaceKHR> Surfaces;
        HashMap<UInt32, VkSwapchainKHR> Swapchains;
        HashMap<UInt32, VkExtent2D> SwapchainExtents;
        VkPipelineLayout PipelineLayout;
        VkPipeline GraphicsPipeline;
        VkPhysicalDevice PhysicalDevice;
        VkDevice LogicalDevice;
        VkQueue GraphicsQueue;
        VkCommandPool CommandPool;
        VkDescriptorPool DescriptorPool;
        VmaAllocator Allocator;
        VkPhysicalDeviceProperties PhysicalDeviceProperties;

        UInt32 GraphicsQueueIdx;
    };
}


#endif //PLUENGINE_COREVK_H
