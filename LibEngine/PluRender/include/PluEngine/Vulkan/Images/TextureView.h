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
    PLU_ENUM(PyNamespace=Plu)
    enum class TextureViewSwizzle
    {
        None,
        AllFromR,
        AllFromG,
        AllFromB,
        RGreyGAlpha
    };

    PLU_ENUM(PyNamespace=Plu)
    enum class TextureViewAspect
    {
        Color,
        Depth,
        DepthStencil
    };

    PLU_STRUCT()
    struct  PLURENDER_API TextureViewCreateInfo
    {
        REFLECTION_BODY_TEXTUREVIEWCREATEINFO()

        TextureViewSwizzle Swizzle = TextureViewSwizzle::None;
        TextureViewAspect Aspect = TextureViewAspect::Color;
    };

    PLU_CLASS(Abstract)
    class PLURENDER_API TextureView : public EngineObject
    {
        REFLECTION_BODY_TEXTUREVIEW()
    private:
        VkImageView mImageView;
        PluVkContext* mContext;
    public:
        TextureView(TextureImage* textureImage, PluVkContext* context, TextureViewCreateInfo createInfo = {});
        TextureView(VkImage image, VkFormat format, PluVkContext* context, TextureViewCreateInfo createInfo = {});
        ~TextureView();

        VkImageView* GetVulkanImageView();
    };
}


#endif //VULKANTEST_TEXTUREVIEW_H
