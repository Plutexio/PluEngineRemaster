#ifndef PLUENGINE_WIN32IMGUIPLATFORMBACKEND_H
#define PLUENGINE_WIN32IMGUIPLATFORMBACKEND_H

#include "PluEngine/Core.h"

#ifdef PLU_PLATFORM_WINDOWS

#include "PluEngine/Platform/ImGuiPlatformBackend.h"

namespace Plu
{
    class Win32ImGuiPlatformBackend final : public IImGuiPlatformBackend
    {
    public:
        void InitForWindow(const TUsePointer<IWindow>& window) override;
        void NewFrame() override;
        void Shutdown() override;

        float GetDpiScale(const TUsePointer<IWindow>& window) override;
    };
}

#endif

#endif //PLUENGINE_WIN32IMGUIPLATFORMBACKEND_H
