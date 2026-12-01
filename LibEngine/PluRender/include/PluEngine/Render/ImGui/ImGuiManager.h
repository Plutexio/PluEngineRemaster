#ifndef PLUENGINE_IMGUIMANAGER_H
#define PLUENGINE_IMGUIMANAGER_H

#include "PluEngine/Core.h"
#include "PluEngine/Core/Objects/EngineObject.h"
#include "PluEngine/Platform/ImGuiPlatformBackend.h"
#include "PluEngine/Platform/WindowsManager.h"
#include "PluEngine/Render/ImGui/ImGuiRendererBackend.h"
#include "PluSTL/Array/Array.h"
#include "ImGuiManager.generated.h"

struct ImFontAtlas;

namespace Plu
{
    PLU_CLASS()
    class PLURENDER_API ImGuiManager final : public EngineObject
    {
        REFLECTION_BODY_IMGUIMANAGER()
    private:
        struct WindowContext
        {
            UInt32 WindowID = 0;
            TUsePointer<IWindow> Window;
            ImGuiContext* Context = nullptr;
            float AppliedDpiScale = 1.0f;
        };

        TOwningPointer<IImGuiPlatformBackend> mPlatformBackend;
        TOwningPointer<IImGuiRendererBackend> mRendererBackend;
        DynamicArray<WindowContext> mWindowContexts;

        ImGuiContext* FindContext(UInt32 windowID) const;
        bool HasContext(UInt32 windowID) const;
        ImFontAtlas* GetSharedFontAtlas() const;
        void RescaleStyleAfterDpiChange(const TUsePointer<IWindow>& window);
        bool InitBackendsForCurrentContext(const TUsePointer<IWindow>& window);
        void DestroyContextAt(size_t index);
    public:
        ImGuiManager() = default;
        ~ImGuiManager() override = default;

        void Initialize(TOwningPointer<IImGuiPlatformBackend> platformBackend,
                        TOwningPointer<IImGuiRendererBackend> rendererBackend);
        void AttachToWindowsManager(const TUsePointer<WindowsManager>& windowsManager);
        [[nodiscard]] ImGuiWindowContextOps MakeWindowContextOps();

        void CreateContextForWindow(const TUsePointer<IWindow>& window);
        void DestroyContextForWindow(UInt32 windowID);

        [[nodiscard]] bool BeginFrame(const TUsePointer<IWindow>& window);
        void EndFrame(const TUsePointer<IWindow>& window);

        void Shutdown();
    };
}

#endif //PLUENGINE_IMGUIMANAGER_H
