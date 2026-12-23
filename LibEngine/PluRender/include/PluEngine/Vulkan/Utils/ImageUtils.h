//
// Created by Plutex on 11/22/26.
//

#ifndef VULKANTEST_IMAGEUTILS_H
#define VULKANTEST_IMAGEUTILS_H

#include "PluEngine/Vulkan/CoreVk.h"
#include "PluEngine/Vulkan/Buffers/Buffer.h"
#include "PluEngine/Vulkan/Images/TextureImage.h"

namespace Plu
{
    void TransitionImageLayout(VkImage image, VkFormat format, VkImageLayout oldLayout, VkImageLayout newLayout, PluVkContext* context, bool depth = false);
    void CopyBufferToImage(Buffer<UInt8>* buffer, TextureImage* image, PluVkContext* context);

    void TransitionImageLayoutInFrame(VkCommandBuffer cmd, VkImage img, VkImageLayout oldL, VkImageLayout newL, VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess, VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess);
}

#endif //VULKANTEST_IMAGEUTILS_H
