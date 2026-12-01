//
// Created by Plutex on 11/22/26.
//

#ifndef VULKANTEST_TEXTURESAMPLER_H
#define VULKANTEST_TEXTURESAMPLER_H

#include "PluEngine/Core/Objects/EngineObject.h"
#include "PluSTL/PluSTL_FWD.h"
#include "PluEngine/Vulkan/CoreVk.h"
#include "TextureSampler.generated.h"

namespace Plu
{
    PLU_CLASS(Abstract)
    class PLURENDER_API TextureSampler : public EngineObject
    {
        REFLECTION_BODY_TEXTURESAMPLER()
    private:
        VkSampler mSampler;
        PluVkContext* mContext = nullptr;
    public:
        TextureSampler(PluVkContext* context);
        ~TextureSampler();

        VkSampler* GetVulkanSampler();
    };
}

#endif //VULKANTEST_TEXTURESAMPLER_H
