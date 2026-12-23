//
// Created by Plutex on 11/22/26.
//

#ifndef VULKANTEST_TEXTUREVIEW_H
#define VULKANTEST_TEXTUREVIEW_H

#include "PluEngine/Vulkan/CoreVk.h"
#include "PluEngine/Vulkan/Images/TextureImage.h"
#include "TextureView.generated.h"

namespace Plu
{
    PLU_CLASS(Abstract)
    class PLURENDER_API TextureView : public EngineObject
    {
        REFLECTION_BODY_TEXTUREVIEW()
    private:
        VkImageView mImageView;
        PluVkContext* mContext;
    public:
        TextureView(TextureImage* textureImage, PluVkContext* context, VkImageAspectFlags aspectFlags = VK_IMAGE_ASPECT_COLOR_BIT);
        TextureView(VkImage image, VkFormat format, PluVkContext* context, VkImageAspectFlags aspectFlags = VK_IMAGE_ASPECT_COLOR_BIT);
        ~TextureView();

        VkImageView* GetVulkanImageView();
    };
}


#endif //VULKANTEST_TEXTUREVIEW_H
