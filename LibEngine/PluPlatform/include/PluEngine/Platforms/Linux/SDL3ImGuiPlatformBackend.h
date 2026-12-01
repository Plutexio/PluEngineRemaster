#ifndef PLUENGINE_SDL3IMGUIPLATFORMBACKEND_H
#define PLUENGINE_SDL3IMGUIPLATFORMBACKEND_H

#include "PluEngine/Core.h"

#ifdef PLU_PLATFORM_LINUX

#include "PluEngine/Platform/ImGuiPlatformBackend.h"

namespace Plu
{
    class SDL3ImGuiPlatformBackend final : public IImGuiPlatformBackend
    {
    public:
        void InitForWindow(const TUsePointer<IWindow>& window) override;
        void NewFrame() override;
        void Shutdown() override;

        float GetDpiScale(const TUsePointer<IWindow>& window) override;
    };
}

#endif

#endif //PLUENGINE_SDL3IMGUIPLATFORMBACKEND_H
