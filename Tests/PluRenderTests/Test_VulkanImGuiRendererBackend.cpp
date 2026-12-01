#include "TestFramework.h"

#include "imgui.h"

#include "PluEngine/Vulkan/ImGui/VulkanImGuiRendererBackend.h"

using namespace Plu;

namespace
{
    bool DestroysWith(ImTextureStatus status, int unusedFrames)
    {
        ImTextureData texture;
        texture.Status = status;
        texture.UnusedFrames = unusedFrames;
        ImVector<ImTextureData*> textures;
        textures.push_back(&texture);
        ImDrawData drawData;
        drawData.Textures = &textures;
        return VulkanImGuiRendererBackend::WillDestroyTextures(drawData);
    }
}

PLU_TEST(VulkanImGuiRendererBackend_RetiredTextureIsAboutToBeDestroyed)
{
    PLU_CHECK(DestroysWith(ImTextureStatus_WantDestroy, static_cast<int>(FramesInFlight)));
    PLU_CHECK(DestroysWith(ImTextureStatus_WantDestroy, static_cast<int>(FramesInFlight) + 3));
}

PLU_TEST(VulkanImGuiRendererBackend_TextureStillCountingDownIsKept)
{
    PLU_CHECK_FALSE(DestroysWith(ImTextureStatus_WantDestroy, static_cast<int>(FramesInFlight) - 1));
}

PLU_TEST(VulkanImGuiRendererBackend_LiveTextureIsKept)
{
    PLU_CHECK_FALSE(DestroysWith(ImTextureStatus_OK, 10));
    PLU_CHECK_FALSE(DestroysWith(ImTextureStatus_WantCreate, 10));
}

PLU_TEST(VulkanImGuiRendererBackend_DrawDataWithoutTextureListDestroysNothing)
{
    ImDrawData drawData;
    drawData.Textures = nullptr;
    PLU_CHECK_FALSE(VulkanImGuiRendererBackend::WillDestroyTextures(drawData));
}
