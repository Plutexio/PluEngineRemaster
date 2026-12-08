//
// Created by Plutex on 11/22/26.
//

#include "PluEngine/Vulkan/Utils/SingleTimCommands.h"

#include <limits>
#include <stdexcept>

namespace
{
    struct ThreadCommandPoolSlot
    {
        const Plu::PluVkContext* Context = nullptr;
        UInt32 Generation = 0;
        Plu::PluVkThreadCommandPool Resources;
    };

    thread_local ThreadCommandPoolSlot gThreadCommandPool;

    void CreateThreadCommandPool(Plu::PluVkContext* context)
    {
        PLU_PROFILE_SCOPE("Vulkan::CreateThreadCommandPool");
        Plu::PluVkThreadCommandPool resources;

        VkCommandPoolCreateInfo poolCreateInfo{};
        poolCreateInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        poolCreateInfo.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
        poolCreateInfo.queueFamilyIndex = context->GraphicsQueueIdx;
        if (vkCreateCommandPool(context->LogicalDevice, &poolCreateInfo, nullptr, &resources.Pool) != VK_SUCCESS) {
            throw std::runtime_error("Thread CommandPool creation");
        }

        VkFenceCreateInfo fenceCreateInfo{};
        fenceCreateInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        if (vkCreateFence(context->LogicalDevice, &fenceCreateInfo, nullptr, &resources.Fence) != VK_SUCCESS) {
            vkDestroyCommandPool(context->LogicalDevice, resources.Pool, nullptr);
            throw std::runtime_error("Thread CommandPool fence creation");
        }

        std::lock_guard guard(context->ThreadCommandPoolsMutex);
        context->ThreadCommandPools.PushBack(resources);
        gThreadCommandPool = {context, context->ThreadCommandPoolsGeneration.load(std::memory_order_relaxed), resources};
    }

    const Plu::PluVkThreadCommandPool& GetThreadCommandPool(Plu::PluVkContext* context)
    {
        const UInt32 generation = context->ThreadCommandPoolsGeneration.load(std::memory_order_acquire);
        if (gThreadCommandPool.Context != context || gThreadCommandPool.Generation != generation) {
            CreateThreadCommandPool(context);
        }
        return gThreadCommandPool.Resources;
    }
}

VkCommandBuffer Plu::BeginSingleTimeCommands(PluVkContext* context) {
    VkCommandBufferAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandPool = GetThreadCommandPool(context).Pool;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer commandBuffer;
    vkAllocateCommandBuffers(context->LogicalDevice, &allocInfo, &commandBuffer);

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    vkBeginCommandBuffer(commandBuffer, &beginInfo);
    return commandBuffer;
}

void Plu::EndSingleTimeCommands(PluVkContext* context, VkCommandBuffer commandBuffer) {
    PLU_PROFILE_SCOPE("Vulkan::EndSingleTimeCommands");
    const PluVkThreadCommandPool& threadPool = GetThreadCommandPool(context);
    vkEndCommandBuffer(commandBuffer);

    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer;

    vkResetFences(context->LogicalDevice, 1, &threadPool.Fence);
    {
        std::lock_guard guard(context->QueueMutex);
        vkQueueSubmit(context->GraphicsQueue, 1, &submitInfo, threadPool.Fence);
    }
    vkWaitForFences(context->LogicalDevice, 1, &threadPool.Fence, VK_TRUE, std::numeric_limits<UInt64>::max());

    vkFreeCommandBuffers(context->LogicalDevice, threadPool.Pool, 1, &commandBuffer);
}

void Plu::WaitDeviceIdle(PluVkContext* context) {
    PLU_PROFILE_SCOPE("Vulkan::WaitDeviceIdle");
    std::lock_guard guard(context->QueueMutex);
    vkDeviceWaitIdle(context->LogicalDevice);
}

void Plu::DestroyThreadCommandPools(PluVkContext* context) {
    std::lock_guard guard(context->ThreadCommandPoolsMutex);
    for (const PluVkThreadCommandPool& threadPool : context->ThreadCommandPools) {
        vkDestroyFence(context->LogicalDevice, threadPool.Fence, nullptr);
        vkDestroyCommandPool(context->LogicalDevice, threadPool.Pool, nullptr);
    }
    context->ThreadCommandPools.Clear();
    context->ThreadCommandPoolsGeneration.fetch_add(1, std::memory_order_release);
}
