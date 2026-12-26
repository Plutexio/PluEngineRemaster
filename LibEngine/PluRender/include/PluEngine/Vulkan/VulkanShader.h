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
    enum class GraphicsPipelineKind
    {
        Scene,       // Mesh vertices, engine pipeline layout, one variant per target format
        DepthPreview // Quad without vertex input, drawn into an ImGui window
    };

    PLU_CLASS()
    class PLURENDER_API VulkanShader : public APIShader
    {
        REFLECTION_BODY_VULKANSHADER()
    private:
        VkShaderModule mVkShaderModule = nullptr;
        PluVkContext* mPluVkContext = nullptr;
    public:
        // Decides which pipelines are built for this shader. Set before they are.
        GraphicsPipelineKind PipelineKind = GraphicsPipelineKind::Scene;

        VulkanShader() = default;
        ~VulkanShader() override;

        bool CreateShader(TUsePointer<Shader> shader, void *apiContextPtr) override;
        VkShaderModule* GetVulkanShader();
    };
}

#endif //PLUENGINE_VULKANSHADER_H
