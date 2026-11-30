//
// Created by Plutex on 11/30/26.
//

#ifndef PLUENGINE_FRAMEBUFFER_H
#define PLUENGINE_FRAMEBUFFER_H
#include "PluEngine/Core/Objects/EngineObject.h"
#include "PluEngine/Vulkan/CoreVk.h"
#include "Framebuffer.generated.h"

namespace Plu
{
    class TextureView;
    PLU_CLASS(Abstract)
    class PLURENDER_API Framebuffer : public EngineObject
    {
        REFLECTION_BODY_FRAMEBUFFER()
    private:
        VkFramebuffer mFramebuffer = VK_NULL_HANDLE;
        PluVkContext* mPluVkContext = nullptr;
    public:
        Framebuffer(TUsePointer<TextureView> view, UVec2 extent, VkRenderPass renderPass, PluVkContext* context);
        ~Framebuffer() override;

        VkFramebuffer* GetVulkanFramebuffer();
    };
}

#endif //PLUENGINE_FRAMEBUFFER_H
