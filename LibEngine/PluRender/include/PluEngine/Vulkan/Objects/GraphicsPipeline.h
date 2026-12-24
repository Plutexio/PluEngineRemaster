//
// Created by Plutex on 12/15/26.
//

#ifndef PLUENGINE_GRAPHICSPIPELINE_H
#define PLUENGINE_GRAPHICSPIPELINE_H

#include "PluEngine/Core/Objects/EngineObject.h"
#include "PluEngine/Vulkan/CoreVk.h"
#include "PluSTL/Hashers/Pointers.h"
#include "GraphicsPipeline.generated.h"

namespace Plu
{
    class VulkanShader;

    struct GraphicsPipelineState
    {
        TUsePointer<VulkanShader> Shader;
        VkFormat ColorFormat = VK_FORMAT_UNDEFINED;
        VkFormat DepthFormat = VK_FORMAT_UNDEFINED;

        bool operator==(const GraphicsPipelineState& other) const = default;
    };

    template<>
    struct DefaultHash<GraphicsPipelineState>
    {
        std::size_t operator()(const GraphicsPipelineState& state) const noexcept
        {
            std::size_t hash = DefaultHash<TUsePointer<VulkanShader>>{}(state.Shader);
            HashCombine(hash, DefaultHash<UInt32>{}(static_cast<UInt32>(state.ColorFormat)));
            HashCombine(hash, DefaultHash<UInt32>{}(static_cast<UInt32>(state.DepthFormat)));
            return hash;
        }
    };

    PLU_CLASS()
    class PLURENDER_API GraphicsPipeline : public EngineObject
    {
        REFLECTION_BODY_GRAPHICSPIPELINE()
    private:
        VkPipeline mPipeline;
        PluVkContext* mVkContext;
    public:
        GraphicsPipeline() = default;
        ~GraphicsPipeline() override;

        void Init(GraphicsPipelineState* graphicsPipelineState, PluVkContext* vkContext);
        VkPipeline GetPipeline();
    };
}

#endif //PLUENGINE_GRAPHICSPIPELINE_H
