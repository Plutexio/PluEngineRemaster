//
// Created by Plutex on 11/30/26.
//

#include "PluEngine/Vulkan/Images/Framebuffer.h"

#include "PluEngine/Vulkan/Images/TextureView.h"

Plu::Framebuffer::Framebuffer(TUsePointer<TextureView> view, UVec2 extent, VkRenderPass renderPass, PluVkContext* context)
{
    VkFramebufferCreateInfo framebufferCreateInfo = {};
    framebufferCreateInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    framebufferCreateInfo.renderPass = renderPass;
    framebufferCreateInfo.attachmentCount = 1;
    framebufferCreateInfo.pAttachments = view->GetVulkanImageView();
    framebufferCreateInfo.width = extent.x;
    framebufferCreateInfo.height = extent.y;
    framebufferCreateInfo.layers = 1;

    mPluVkContext = context;

    VkResult res = vkCreateFramebuffer(context->LogicalDevice, &framebufferCreateInfo, nullptr, &mFramebuffer);
    if (res != VK_SUCCESS) {
        PLU_CORE_ERROR("Error creating Framebuffer!");
        mFramebuffer = VK_NULL_HANDLE;
        return;
    }
}

Plu::Framebuffer::~Framebuffer()
{
    if (mFramebuffer) {
        vkDestroyFramebuffer(mPluVkContext->LogicalDevice, mFramebuffer, nullptr);
    }
}

VkFramebuffer* Plu::Framebuffer::GetVulkanFramebuffer()
{
    return &mFramebuffer;
}
