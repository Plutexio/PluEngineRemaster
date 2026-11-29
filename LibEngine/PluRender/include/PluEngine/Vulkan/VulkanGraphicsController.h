//
// Created by Plutex on 11/25/26.
//

#ifndef PLUENGINE_VULKANINITIALIZER_H
#define PLUENGINE_VULKANINITIALIZER_H

#include "PluEngine/Render/GraphicsAPIController.h"
#include "PluEngine/Vulkan/CoreVk.h"
#include "VulkanGraphicsController.generated.h"

namespace Plu
{
    class TextureView;

    struct PushConstants
    {
        Matrix4 ModelMatrix;
        VkDeviceAddress FrameData;
        UInt32 TextureIndex;
    };

    PLU_ENUM(PyNamespace=Plu)
    enum class PhysicalDevicePreference
    {
        DontCare,
        Discrete,
        Integrated
    };

    PLU_CLASS()
    class PLURENDER_API VulkanGraphicsController final : public GraphicsApiController
    {
        REFLECTION_BODY_VULKANGRAPHICSCONTROLLER()
    private:
        PluVkContext mPluVkContext = {};
        DynamicArray<TUsePointer<TextureView>> mSwapchainImageViews;
        std::atomic_bool mIsReadyToRender = false;

        VkRenderPass mRenderPass = nullptr;
        VkDescriptorSetLayout mDescriptorSetLayout = nullptr;
        VkDescriptorSet mDescriptorSet = nullptr;


        void CreateInstance();
        void ChoosePhysicalDevice(PhysicalDevicePreference preference);
        void CreateLogicalDeviceAndQueues();
        void CreateAllocator();
        void CreateSurface();

        void CreateSwapchain();
        void CreateSwapchainImageViews();

        void CreateRenderPass();
        void CreatePipelineLayout();
        void CreatePipeline();

        void CreateDescriptorPool();
        void CreateDescriptorSetLayout();
        void AllocateDescriptorSet();
    public:
        VulkanGraphicsController() = default;
        ~VulkanGraphicsController() override = default;

        //Some constants
        static constexpr VkFormat SwapchainImageFormat = VK_FORMAT_B8G8R8A8_SRGB;
        static constexpr UInt64 MaxTextures = 2048;

        bool IsReadyToRender() override;
        String APIShaderLangName() override;

        void Init() override;
        void Shutdown() override;
    };
}

#endif //PLUENGINE_VULKANINITIALIZER_H
