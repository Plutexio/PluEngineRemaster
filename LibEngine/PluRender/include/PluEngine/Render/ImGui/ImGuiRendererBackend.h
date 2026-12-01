#ifndef PLUENGINE_IMGUIRENDERERBACKEND_H
#define PLUENGINE_IMGUIRENDERERBACKEND_H

#include "PluEngine/Core.h"
#include "PluSTL/PluSTL_FWD.h"

struct ImGuiContext;

namespace Plu
{
    class IWindow;

    class PLURENDER_API IImGuiRendererBackend
    {
    public:
        virtual ~IImGuiRendererBackend() = default;

        virtual bool InitForWindow(const TUsePointer<IWindow>& window) = 0;
        virtual void NewFrame() = 0;
        virtual void SubmitDrawData(UInt32 windowID, ImGuiContext* context) = 0;
        virtual void DiscardDrawData(UInt32 windowID) = 0;
        virtual void ShutdownForWindow(UInt32 windowID) = 0;
    };
}

#endif //PLUENGINE_IMGUIRENDERERBACKEND_H
