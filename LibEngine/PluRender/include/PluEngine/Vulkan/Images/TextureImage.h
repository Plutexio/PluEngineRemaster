//
// Created by Plutex on 11/22/26.
//

#ifndef VULKANTEST_TEXTUREIMAGE_H
#define VULKANTEST_TEXTUREIMAGE_H

#include "PluSTL/PluSTL_FWD.h"
#include "PluEngine/Vulkan/CoreVk.h"
#include "PluEngine/AssetTypes/Image/ImageInfo.h"
#include "TextureImage.generated.h"

namespace Plu
{
    PLU_CLASS(Abstract)
    class PLURENDER_API TextureImage : public EngineObject
    {
        REFLECTION_BODY_TEXTUREIMAGE()
    private:
        VkImage mImage = nullptr;
        VmaAllocation mImageAllocation = nullptr;
        TOwningPointer<ImageInfo> mImageInfo;
        PluVkContext* mContext = nullptr;

        VkFormat mImageFormat;
    public:
        TextureImage(TUsePointer<ImageInfo> imageInfo, VkFormat imageFormat, VkImageTiling tiling, VkImageUsageFlags usage, PluVkContext* context);
        ~TextureImage();

        TUsePointer<ImageInfo> GetInfo();
        VkImage* GetVulkanImage();
        VkFormat GetImageFormat();
        UInt64 GetAllocationSize() const; // Bytes of GPU memory behind the image

        TOwningPointer<ImageInfo> GetInfoAsOwner();
    };
}
#endif //VULKANTEST_TEXTUREIMAGE_H
