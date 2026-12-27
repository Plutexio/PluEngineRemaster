//
// Created by Plutex on 11/26/26.
//

#ifndef PLUENGINE_WINDOWSPLATFORM_H
#define PLUENGINE_WINDOWSPLATFORM_H

#include "PluEngine/Core.h"

#ifdef PLU_PLATFORM_WINDOWS
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "PluEngine/Platform/Platform.h"
#include "WindowsPlatform.generated.h"

namespace Plu
{
    PLU_CLASS()
    class PLUPLATFORM_API WindowsPlatform : public IPlatform
    {
        REFLECTION_BODY_WINDOWSPLATFORM()
    private:
        HWND mConsoleWindow = nullptr;
    public:
        explicit WindowsPlatform() = default;
        ~WindowsPlatform() override = default;

        void Init() override;
        void Shutdown() override;

        void PollEvents() override;
        void WaitForEvents(float timeoutSeconds) override;

        void SpawnConsoleWindow() override;

        DynamicArray<const char*> GetRequiredVulkanInstanceExtensions() override;
        bool GetVulkanPresentationSupport(VkInstance instance, VkPhysicalDevice physicalDevice,
                                          UInt32 queueFamilyIndex) override;
        bool CreateVulkanSurface(const TUsePointer<IWindow>& window, VkInstance instance,
                                 VkSurfaceKHR* outSurface) override;

        TOwningPointer<IImGuiPlatformBackend> CreateImGuiPlatformBackend() override;
    };
}
#endif

#endif //PLUENGINE_WINDOWSPLATFORM_H
