#ifndef PLUENGINE_IMGUIPLATFORMBACKEND_H
#define PLUENGINE_IMGUIPLATFORMBACKEND_H

#include "PluEngine/Core.h"
#include "PluSTL/PluSTL_FWD.h"

namespace Plu
{
    class IWindow;

    class PLUPLATFORM_API IImGuiPlatformBackend
    {
    public:
        virtual ~IImGuiPlatformBackend() = default;

        virtual void InitForWindow(const TUsePointer<IWindow>& window) = 0;
        virtual void NewFrame() = 0;
        virtual void Shutdown() = 0;

        virtual float GetDpiScale(const TUsePointer<IWindow>& window) = 0;
    };
}

#endif //PLUENGINE_IMGUIPLATFORMBACKEND_H
