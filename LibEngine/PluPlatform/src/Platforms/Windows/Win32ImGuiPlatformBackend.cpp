#include "PluEngine/Platforms/Windows/Win32ImGuiPlatformBackend.h"

#ifdef PLU_PLATFORM_WINDOWS

#include "imgui.h"
#include "imgui_impl_win32.h"

#include "PluEngine/Platform/Window.h"
#include "PluEngine/Timer.h"

namespace Plu
{
    void Win32ImGuiPlatformBackend::InitForWindow(const TUsePointer<IWindow>& window)
    {
        PLU_PROFILE_SCOPE("Win32ImGuiPlatformBackend::InitForWindow");
        ImGui_ImplWin32_Init(window->GetWindowHandle());
    }

    void Win32ImGuiPlatformBackend::NewFrame()
    {
        ImGui_ImplWin32_NewFrame();
    }

    void Win32ImGuiPlatformBackend::Shutdown()
    {
        ImGui_ImplWin32_Shutdown();
    }

    float Win32ImGuiPlatformBackend::GetDpiScale(const TUsePointer<IWindow>& window)
    {
        return ImGui_ImplWin32_GetDpiScaleForHwnd(window->GetWindowHandle());
    }
}

#endif
