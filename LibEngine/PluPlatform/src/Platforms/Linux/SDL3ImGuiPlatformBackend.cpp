#include "PluEngine/Platforms/Linux/SDL3ImGuiPlatformBackend.h"

#ifdef PLU_PLATFORM_LINUX

#include <SDL3/SDL.h>
#include "imgui.h"
#include "imgui_impl_sdl3.h"

#include "PluEngine/Platform/Window.h"
#include "PluEngine/Timer.h"

namespace Plu
{
    static SDL_Window* GetSDLWindow(const TUsePointer<IWindow>& window)
    {
        return static_cast<SDL_Window*>(window->GetWindowHandle());
    }

    void SDL3ImGuiPlatformBackend::InitForWindow(const TUsePointer<IWindow>& window)
    {
        PLU_PROFILE_SCOPE("SDL3ImGuiPlatformBackend::InitForWindow");
        ImGui_ImplSDL3_InitForOther(GetSDLWindow(window));
        ImGui::GetIO().ConfigDpiScaleFonts = true;
    }

    void SDL3ImGuiPlatformBackend::NewFrame()
    {
        ImGui_ImplSDL3_NewFrame();
    }

    void SDL3ImGuiPlatformBackend::Shutdown()
    {
        ImGui_ImplSDL3_Shutdown();
    }

    float SDL3ImGuiPlatformBackend::GetDpiScale(const TUsePointer<IWindow>& window)
    {
        SDL_Window* sdlWindow = GetSDLWindow(window);
        const float displayScale = SDL_GetWindowDisplayScale(sdlWindow);
        const float pixelDensity = SDL_GetWindowPixelDensity(sdlWindow);
        if (displayScale <= 0.0f || pixelDensity <= 0.0f) return 1.0f;
        const float scaleNotCoveredByFramebuffer = displayScale / pixelDensity;
        return scaleNotCoveredByFramebuffer;
    }
}

#endif
