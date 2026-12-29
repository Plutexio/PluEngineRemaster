//
// Created by Plutex on 11/22/26.
//

#include "PluEngine/Vulkan/Images/TextureView.h"

#include "PluBase/Log.h"

Plu::TextureView::TextureView(TextureImage *textureImage, PluVkContext* context, TextureViewCreateInfo createInfo) : TextureView(*textureImage->GetVulkanImage(), textureImage->GetImageFormat(), context, createInfo) {}
Plu::TextureView::TextureView(VkImage image, VkFormat format, PluVkContext* context, TextureViewCreateInfo createInfo) {
    mContext = context;

    if (!image) {
        PLU_CORE_ERROR("Invalid texture for TextureView!");
        return;
    }

    VkImageViewCreateInfo viewCreateInfo{};
    viewCreateInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewCreateInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewCreateInfo.image = image;
    viewCreateInfo.format = format;
    switch (createInfo.Aspect) {
        case TextureViewAspect::Color:
            viewCreateInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            break;
        case TextureViewAspect::Depth:
            viewCreateInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
            break;
        case TextureViewAspect::DepthStencil:
            viewCreateInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
            break;
    }
    viewCreateInfo.subresourceRange.baseMipLevel = 0;
    viewCreateInfo.subresourceRange.levelCount = 1;
    viewCreateInfo.subresourceRange.baseArrayLayer = 0;
    viewCreateInfo.subresourceRange.layerCount = 1;

    switch (createInfo.Swizzle) {
        case TextureViewSwizzle::None:
            break;
        case TextureViewSwizzle::AllFromR:
            viewCreateInfo.components = {
                .r = VK_COMPONENT_SWIZZLE_R,
                .g = VK_COMPONENT_SWIZZLE_R,
                .b = VK_COMPONENT_SWIZZLE_R,
                .a = VK_COMPONENT_SWIZZLE_ONE
            };
            break;
        case TextureViewSwizzle::AllFromG:
            viewCreateInfo.components = {
                .r = VK_COMPONENT_SWIZZLE_G,
                .g = VK_COMPONENT_SWIZZLE_G,
                .b = VK_COMPONENT_SWIZZLE_G,
                .a = VK_COMPONENT_SWIZZLE_ONE
            };
            break;
        case TextureViewSwizzle::AllFromB:
            viewCreateInfo.components = {
                .r = VK_COMPONENT_SWIZZLE_B,
                .g = VK_COMPONENT_SWIZZLE_B,
                .b = VK_COMPONENT_SWIZZLE_B,
                .a = VK_COMPONENT_SWIZZLE_ONE
            };
            break;
        case TextureViewSwizzle::RGreyGAlpha:
            viewCreateInfo.components = {
                .r = VK_COMPONENT_SWIZZLE_R,
                .g = VK_COMPONENT_SWIZZLE_R,
                .b = VK_COMPONENT_SWIZZLE_R,
                .a = VK_COMPONENT_SWIZZLE_G
            };
            break;
    }

    VkResult res = vkCreateImageView(context->LogicalDevice, &viewCreateInfo, nullptr, &mImageView);
    if (res != VK_SUCCESS) {
        PLU_CORE_ERROR("Error while creating ImageView!");
        mImageView = nullptr;
        return;
    }
}

Plu::TextureView::~TextureView() {
    if (!mImageView) return;
    vkDestroyImageView(mContext->LogicalDevice, mImageView, nullptr);
}

VkImageView* Plu::TextureView::GetVulkanImageView() {
    return &mImageView;
}
