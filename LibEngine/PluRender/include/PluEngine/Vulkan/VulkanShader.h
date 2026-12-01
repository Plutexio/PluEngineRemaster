//
// Created by Plutex on 11/30/26.
//

#ifndef PLUENGINE_VULKANSHADER_H
#define PLUENGINE_VULKANSHADER_H
#include "PluEngine/Render/Shaders/APIShader.h"
#include "PluEngine/Vulkan/CoreVk.h"
#include "VulkanShader.generated.h"

namespace Plu
{
    PLU_CLASS()
    class PLURENDER_API VulkanShader : public APIShader
    {
        REFLECTION_BODY_VULKANSHADER()
    private:
        VkShaderModule mVkShaderModule = nullptr;
        PluVkContext* mPluVkContext = nullptr;
    public:
        VulkanShader() = default;
        ~VulkanShader() override;

        bool CreateShader(TUsePointer<Shader> shader, void *apiContextPtr) override;
        VkShaderModule* GetVulkanShader();
    };
}

#endif //PLUENGINE_VULKANSHADER_H
