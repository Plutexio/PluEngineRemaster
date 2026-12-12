//
// Created by Plutex on 11/25/26.
//

#ifndef PLUENGINE_VULKANINITIALIZER_H
#define PLUENGINE_VULKANINITIALIZER_H

#include "PluEngine/Render/GraphicsAPIController.h"
#include "PluEngine/Vulkan/CoreVk.h"
#include "PluEngine/Vulkan/VulkanValidationSettings.h"
#include "VulkanGraphicsController.generated.h"
#include "Buffers/Buffer.h"
#include "Buffers/PushConstantsBuffer.h"
#include "PluSTL/Concurrent/ConcurrentArray.h"
#include "PluSTL/Concurrent/ConcurrentHashSet.h"

namespace Plu
{
    class TextureImage;
    class VertexBuffer;
    class IndexBuffer;
    class VulkanImGuiRendererBackend;
    class VulkanShader;
    class TextureView;

    struct PushConstants
    {
        Matrix4 ModelMatrix;
        VkDeviceAddress FrameData;
    };

    PLU_ENUM(PyNamespace=Plu)
    enum class PhysicalDevicePreference
    {
        DontCare,
        Discrete,
        Integrated
    };

    struct RenderTargetVkImpl
    {
        TUsePointer<TextureImage> Image;
        TUsePointer<TextureView> View;
        PluUUID Uuid;
    };

    PLU_CLASS()
    class PLURENDER_API VulkanGraphicsController final : public GraphicsApiController
    {
        REFLECTION_BODY_VULKANGRAPHICSCONTROLLER()
    private:
        PluVkContext mPluVkContext = {};
        VulkanValidationSettings mValidationSettings;

        StaticArray<VkCommandBuffer, FramesInFlight> mCommandBuffers = {};
        StaticArray<VkFence, FramesInFlight> mInFlightFences = {};
        StaticArray<TOwningPointer<PushConstantsBuffer<ShaderFrameData>>, FramesInFlight> mFrameData = {};

        ConcurrentHashSet<UInt32> mHandledWindows;

        std::atomic_bool mIsReadyToRender = false;
        UInt32 mCurrentFrame = 0;

        VkDescriptorSetLayout mDescriptorSetLayout = nullptr;
        VkDescriptorSet mDescriptorSet = nullptr;

        ConcurrentArray<TUsePointer<VulkanShader>> mShaders;
        ConcurrentArray<TUsePointer<Shader>> mLoadedShaders;

        std::atomic_bool mRebuildPipeline = false;
        std::atomic_bool mCommandBuffersStarted = false;

        TUsePointer<VulkanImGuiRendererBackend> mImGuiRendererBackend;

        ConcurrentHashSet<PluUUIDType> mMeshesInLoading;
        ConcurrentHashMap<PluUUIDType, std::pair<TOwningPointer<IndexBuffer>, TOwningPointer<VertexBuffer>>> mMeshesBuffers;

        //Render Targets
        ConcurrentHashMap<PluUUIDType, RenderTargetVkImpl> mRenderTargets;
        std::atomic<PluUUIDType> mCurrentRenderTargetID = 1;
        ConcurrentArray<std::pair<PluUUIDType, IVec2>> mTargetsToResize;
        DynamicArray<std::pair<UInt8, RenderTargetVkImpl>> mTargetsToDestroy;

        //When any modifications to Pipelines or Shaders happen
        std::mutex mPipelineShaderMutex;
        std::mutex mSwapchainMutex;

        void CreateInstance();
        void CreateDebugMessenger(const VkDebugUtilsMessengerCreateInfoEXT& createInfo);
        void DestroyDebugMessenger();
        void ChoosePhysicalDevice(PhysicalDevicePreference preference);
        void CreateLogicalDeviceAndQueues();
        void CreateAllocator();

        void CreateSurface(TUsePointer<IWindow> window);
        void CreateSwapchain(TUsePointer<IWindow> window);
        void CreateSwapchainImageViews(TUsePointer<IWindow> window);
        void CreateSemaphores(TUsePointer<IWindow> window);

        void CreatePipelineLayout();
        void CreatePipeline(bool lockMutex = true);

        void CreateDescriptorPool();
        void CreateDescriptorSetLayout();
        void AllocateDescriptorSet();
        void PrepareShaderData();

        void CreateCommandPool();
        void AllocateCommandBuffers();
        void CreateFences();

        //Internals
        void LoadShaderInternal(const TUsePointer<Shader>& shader, bool lockMutex);
        void RenderWindow(UInt32 window, UInt32 imageIdx);
        void ResizeRenderTargetImpl(PluUUID uuid, IVec2 size);
        void DestroyRenderTarget(RenderTargetVkImpl rtVkImpl);

        bool IsMeshLoaded(PluUUID uuid, bool skeletal);

        //Cleanup
        void DestroyPipeline(bool lockMutex);
        void CleanupAfterWindow(TUsePointer<IWindow> window);
        void CleanupSwapchain(TUsePointer<IWindow> window);
    public:
        VulkanGraphicsController() = default;
        ~VulkanGraphicsController() override = default;

        //Some constants
        static constexpr VkFormat SwapchainImageFormat = VK_FORMAT_B8G8R8A8_UNORM;
        static constexpr UInt64 MaxTextures = 2048;

        bool IsReadyToRender() override;
        String APIShaderLangName() override;

        void LoadShader(TUsePointer<Shader> shader) override;
        void LoadMesh(TUsePointer<StaticMesh> staticMesh) override;
        void LoadMesh(TUsePointer<SkeletalMesh> skeletalMesh) override;

        PluUUID CreateRenderTarget(RenderTargetInfo *renderTargetInfo) override;
        void ResizeRenderTarget(PluUUID renderTargetUUID, int w, int h) override;
        ImTextureID GetImGuiTexture(PluUUIDType renderTarget) override;

        bool IsMeshLoaded(TUsePointer<StaticMesh> staticMesh) override;
        bool IsMeshLoaded(TUsePointer<SkeletalMesh> skeletalMesh) override;

        void RenderView(Plu::RenderView *renderView) override;

        void HandleNewWindow(TUsePointer<IWindow> window) override;
        void HandleWindowResize(TUsePointer<IWindow> window) override;

        TOwningPointer<IImGuiRendererBackend> CreateImGuiRendererBackend() override;
        void RequestPipelineRebuild();

        void Init(TUsePointer<SceneRenderer> sceneRenderer) override;
        void OnUpdate(float deltaTime) override;
        void Shutdown() override;
    };
}

#endif //PLUENGINE_VULKANINITIALIZER_H
