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
#include "Objects/GraphicsPipeline.h"
#include "PluSTL/Concurrent/ConcurrentHashSet.h"
#include "PluSTL/Concurrent/ConcurrentQueue.h"

namespace Plu
{
    class TextureSampler;
    struct ShaderInfo;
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
        VkDeviceAddress ShaderParameters;
    };

    PLU_ENUM(PyNamespace=Plu)
    enum class PhysicalDevicePreference
    {
        DontCare,
        Discrete,
        Integrated
    };

    enum class TextureViewAspect;
    enum class TextureViewSwizzle;

    struct RenderTargetVkImpl
    {
        TUsePointer<TextureImage> Image;
        TUsePointer<TextureView> View;

        TUsePointer<TextureImage> DepthImage;
        TUsePointer<TextureView> DepthView;
        TUsePointer<TextureView> DepthViewImGui;
        StaticArray<TUsePointer<TextureView>, 3> ChannelViewsImGui;

        PluUUID Uuid;
        String Name;
        RenderTargetType Type = RenderTargetType::COLOR3;
        UInt64 SampleTextureIdx = -1;
        bool CanBeSampled = false;

        [[nodiscard]] bool HasColor() const;
        [[nodiscard]] bool HasDepth() const;
    };

    PLU_CLASS()
    class PLURENDER_API VulkanGraphicsController final : public GraphicsApiController
    {
        REFLECTION_BODY_VULKANGRAPHICSCONTROLLER()
    public:
        //Some constants
        static constexpr VkFormat SwapchainImageFormat = VK_FORMAT_B8G8R8A8_UNORM;
        static constexpr UInt64 MaxTextures = 2048;
    private:
        PluVkContext mPluVkContext = {};
        VulkanValidationSettings mValidationSettings;

        StaticArray<VkCommandBuffer, FramesInFlight> mCommandBuffers = {};
        StaticArray<VkFence, FramesInFlight> mInFlightFences = {};
        StaticArray<DynamicArray<TOwningPointer<PushConstantsBuffer<ShaderFrameData>>>, FramesInFlight> mViewDataBuffers = {};
        UInt64 mViewsRecordedThisFrame = 0;

        ConcurrentHashSet<UInt32> mHandledWindows;

        std::atomic_bool mIsReadyToRender = false;
        UInt32 mCurrentFrame = 0;

        VkDescriptorSetLayout mDescriptorSetLayout = nullptr;
        VkDescriptorSet mDescriptorSet = nullptr;

        struct ShaderToDestroy
        {
            Int32 FramesPassed = 0;
            TUsePointer<VulkanShader> Shader;
            DynamicArray<TUsePointer<GraphicsPipeline>> Pipelines;
        };

        ConcurrentHashMap<PluUUIDType, TUsePointer<VulkanShader>> mShaders;
        ConcurrentQueue<ShaderToDestroy> mShadersToDestroy;
        DynamicArray<ShaderToDestroy> mRetiredShaders;

        std::atomic_bool mRebuildPipeline = false;
        std::atomic_bool mCommandBuffersStarted = false;

        TUsePointer<VulkanImGuiRendererBackend> mImGuiRendererBackend;
        std::atomic<PluUUIDType> mPurpleShaderUuid = 0;
        std::atomic<PluUUIDType> mNormalDebugShaderUuid = 0;
        std::atomic<PluUUIDType> mDepthPreviewShaderUuid = 0;

        ConcurrentHashMap<GraphicsPipelineState, TUsePointer<GraphicsPipeline>> mGraphicsPipelines;

        ConcurrentHashSet<PluUUIDType> mMeshesInLoading;
        ConcurrentHashMap<PluUUIDType, std::pair<TOwningPointer<IndexBuffer>, TOwningPointer<VertexBuffer>>> mMeshesBuffers;

        TUsePointer<TextureSampler> mSampler;
        struct TextureVkItems
        {
            StaticArray<TUsePointer<TextureView>, 3> ChannelViewsImGui;
            TUsePointer<TextureImage> Image;
            TUsePointer<TextureView> View;
            Int64 Index = -1;
            bool IsRenderTarget = false;
        };
        ConcurrentHashSet<PluUUIDType> mTexturesInLoading;
        ConcurrentHashMap<PluUUIDType, TextureVkItems> mTextures;
        ConcurrentQueue<UInt64> mTexturesFreeSlots;

        HashMap<UInt64, HashSet<UInt64>> mMaterialsThatUpdated;
        StaticArray<HashMap<PluUUIDType, TOwningPointer<Buffer<char>>>, FramesInFlight> mMaterialBuffers;

        //Render Targets
        ConcurrentHashMap<PluUUIDType, RenderTargetVkImpl> mRenderTargets;
        std::atomic<PluUUIDType> mCurrentRenderTargetID = 1;
        ConcurrentQueue<std::pair<PluUUIDType, IVec2>> mTargetsToResize;
        DynamicArray<std::pair<UInt8, RenderTargetVkImpl>> mTargetsToDestroy;

        //When any modifications to Shaders happen
        std::mutex mSwapchainMutex;

        DynamicArray<GraphicsPipelineState> GetPipelineVariants(TUsePointer<VulkanShader> shader) const;
        TUsePointer<GraphicsPipeline> FindPipeline(PluUUIDType shaderUuid, VkFormat colorFormat, VkFormat depthFormat) const;

        void CollectRetiredShaders();
        void DestroyRetiredShader(const ShaderToDestroy& retired);
        void UpdateRetiredShaders();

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
        void CreateDepthPreviewPipelineLayout();

        void CreateDescriptorPool();
        void CreateDescriptorSetLayout();
        void AllocateDescriptorSet();
        void UpdateDescriptorSet(UInt64 index, TUsePointer<TextureView> view) const;
        TUsePointer<PushConstantsBuffer<ShaderFrameData>> AcquireViewDataBuffer();

        void CreateSampler();

        void CreateCommandPool();
        void AllocateCommandBuffers();
        void CreateFences();

        void FindDepthFormat();

        //Internals
        void RenderWindow(UInt32 window, UInt32 imageIdx);
        void ResizeRenderTargetImpl(PluUUID uuid, IVec2 size);
        void CreateRenderTargetImages(RenderTargetVkImpl& target, IVec2 size);
        TUsePointer<TextureView> CreatePreviewView(const TUsePointer<TextureImage>& image, TextureViewAspect aspect, TextureViewSwizzle swizzle);
        void DestroyRenderTarget(RenderTargetVkImpl rtVkImpl);

        bool IsMeshLoaded(PluUUID uuid, bool skeletal);

        //Cleanup
        void CleanupAfterWindow(TUsePointer<IWindow> window);
        void CleanupSwapchain(TUsePointer<IWindow> window);
    public:
        VulkanGraphicsController() = default;
        ~VulkanGraphicsController() override = default;

        bool IsReadyToRender() override;
        String APIShaderLangName() override;

        void NewShader(TUsePointer<Shader> shader, TUsePointer<ShaderInfo> shaderInfo) override;
        void LoadSpecialShader(TUsePointer<Shader> shader, TUsePointer<ShaderInfo> shaderInfo, SpecialShader type) override;
        void LoadMesh(TUsePointer<StaticMesh> staticMesh) override;
        void LoadMesh(TUsePointer<SkeletalMesh> skeletalMesh) override;

        PluUUID CreateRenderTarget(RenderTargetInfo *renderTargetInfo) override;
        void ResizeRenderTarget(PluUUID renderTargetUUID, int w, int h) override;
        void ReleaseRenderTarget(PluUUID renderTargetUUID) override;
        ImTextureID GetImGuiTexture(PluUUIDType renderTarget, ColorChannel channel) override;
        ImTextureID GetImGuiTextureForTexture(PluUUIDType textureUuid, ColorChannel channel) override;
        void DrawRenderTargetDepth(ImDrawList* drawList, PluUUIDType renderTarget, const Vec2& min, const Vec2& max, const Vec2& range) override;
        DynamicArray<RenderTargetUIInfo> GetRenderTargetsInfo() override;
        IVec2 GetRenderTargetSize(PluUUID uuid, bool depthAttachmentSize) override;

        bool IsMeshLoaded(TUsePointer<StaticMesh> staticMesh) override;
        bool IsMeshLoaded(TUsePointer<SkeletalMesh> skeletalMesh) override;

        bool IsTextureLoaded(PluUUID uuid) override;
        PluUUID LoadTexture(TUsePointer<ImageInfo> info) override;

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
