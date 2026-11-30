//
// Created by Plutex on 11/30/26.
//

#include "PluEngine/Vulkan/VkUtils.h"

UVec2 Plu::VkToGlm(VkExtent2D vk)
{
    return {vk.width, vk.height};
}
