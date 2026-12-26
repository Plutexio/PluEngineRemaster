#ifndef PLUENGINE_VULKANIMGUIRENDERERBACKEND_H
#define PLUENGINE_VULKANIMGUIRENDERERBACKEND_H

#include "PluEngine/Render/ImGui/ImGuiRendererBackend.h"
#include "PluEngine/PluTypes.h"
#include "PluEngine/Vulkan/CoreVk.h"
#include "PluSTL/HashMap/HashMap.h"

struct ImDrawData;
struct ImDrawList;

namespace Plu
{
    class VulkanGraphicsController;
    struct ApplicationInfo;
    class TextureSampler;

    class PLURENDER_API VulkanImGuiRendererBackend final : public IImGuiRendererBackend
    {
    private:
        PluVkContext* mContext = nullptr;
        VkFormat mFormat;
        VkDescriptorPool mSharedDescriptorPool = VK_NULL_HANDLE;
        UInt32 mContextsCreatedThisSession = 0;
        HashMap<UInt32, ImGuiContext*> mContextsWithUndrawnData;

        HashMap<VkImageView, VkDescriptorSet> mTextureIDCache;

        void CreateSharedDescriptorPool();
    public:
        // Push constants of the DepthPreview shader.
        struct DepthPreviewConstants
        {
            Vec4 Rect;
            Vec2 Range;
        };

        static constexpr UInt32 kMaxImGuiContextsPerSession = 1024;

        VulkanImGuiRendererBackend(PluVkContext* context, VkFormat format);
        ~VulkanImGuiRendererBackend() override;

        bool InitForWindow(const TUsePointer<IWindow>& window) override;
        void NewFrame() override;
        void SubmitDrawData(UInt32 windowID, ImGuiContext* context) override;
        void DiscardDrawData(UInt32 windowID) override;
        void ShutdownForWindow(UInt32 windowID) override;

        static bool WillDestroyTextures(const ImDrawData& drawData);

        void RecordWindow(UInt32 windowID, VkCommandBuffer commandBuffer);

        ImTextureID CreateTextureForImGui(VkImageView view);
        void DestroyTextureForImGui(VkImageView view);

        // Queues a depth image into the draw list, depth range.x..range.y shown as black..white.
        // Goes through a draw callback: ImGui's own shader can only multiply the sampled color.
        void DrawDepthImage(ImDrawList* drawList, VkPipeline depthPreviewPipeline, VkImageView view, const Vec2& min, const Vec2& max, const Vec2& range);
    };
}

#endif //PLUENGINE_VULKANIMGUIRENDERERBACKEND_H
