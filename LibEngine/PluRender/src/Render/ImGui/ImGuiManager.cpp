#include "PluEngine/Render/ImGui/ImGuiManager.h"

#include "imgui.h"

#include "PluBase/Log.h"
#include "PluEngine/Platform/Window.h"
#include "PluEngine/Render/ImGui/ImGuiEngineStyle.h"
#include "PluEngine/Timer.h"

namespace Plu
{
    namespace
    {
        class ScopedImGuiContext
        {
        public:
            explicit ScopedImGuiContext(ImGuiContext* context) : mPrevious(ImGui::GetCurrentContext())
            {
                ImGui::SetCurrentContext(context);
            }

            ~ScopedImGuiContext()
            {
                ImGui::SetCurrentContext(mPrevious);
            }

            void ForgetPreviousIf(const ImGuiContext* destroyedContext)
            {
                if (mPrevious == destroyedContext) mPrevious = nullptr;
            }

            ScopedImGuiContext(const ScopedImGuiContext&) = delete;
            ScopedImGuiContext& operator=(const ScopedImGuiContext&) = delete;
        private:
            ImGuiContext* mPrevious;
        };

        void ConfigureCurrentContext()
        {
            ImGuiIO& io = ImGui::GetIO();
            io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
            io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
            io.IniFilename = nullptr;
        }

        void KeepOnlyTexturesOwnedByCurrentContext()
        {
            ImVector<ImTextureData*>& textures = ImGui::GetPlatformIO().Textures;
            const ImFontAtlas* atlas = ImGui::GetIO().Fonts;
            const bool ownsAtlas = atlas->OwnerContext == ImGui::GetCurrentContext();

            textures.resize(0);
            if (!ownsAtlas) return;
            for (ImTextureData* texture : atlas->TexList) {
                textures.push_back(texture);
            }
        }
    }

    void ImGuiManager::Initialize(TOwningPointer<IImGuiPlatformBackend> platformBackend,
                                  TOwningPointer<IImGuiRendererBackend> rendererBackend)
    {
        mPlatformBackend = std::move(platformBackend);
        mRendererBackend = std::move(rendererBackend);
    }

    void ImGuiManager::AttachToWindowsManager(const TUsePointer<WindowsManager>& windowsManager)
    {
        windowsManager->SetImGuiContextOps(MakeWindowContextOps());
        for (const TOwningPointer<IWindow>& existingWindow : windowsManager->GetWindows()) {
            CreateContextForWindow(existingWindow);
        }
    }

    ImGuiWindowContextOps ImGuiManager::MakeWindowContextOps()
    {
        ImGuiWindowContextOps ops;
        ops.CreateForWindow = [this](TUsePointer<IWindow> window) { CreateContextForWindow(window); };
        ops.RequestTeardown = [this](UInt32 windowID) {
            if (mRendererBackend) mRendererBackend->DiscardDrawData(windowID);
        };
        ops.IsTornDown = [](UInt32) { return true; };
        ops.DestroyForWindow = [this](UInt32 windowID) { DestroyContextForWindow(windowID); };
        return ops;
    }

    ImGuiContext* ImGuiManager::FindContext(UInt32 windowID) const
    {
        for (const WindowContext& windowContext : mWindowContexts) {
            if (windowContext.WindowID == windowID) return windowContext.Context;
        }
        return nullptr;
    }

    bool ImGuiManager::HasContext(UInt32 windowID) const
    {
        return FindContext(windowID) != nullptr;
    }

    ImFontAtlas* ImGuiManager::GetSharedFontAtlas() const
    {
        if (mWindowContexts.IsEmpty()) return nullptr;
        const ScopedImGuiContext atlasOwner(mWindowContexts[0].Context);
        return ImGui::GetIO().Fonts;
    }

    bool ImGuiManager::InitBackendsForCurrentContext(const TUsePointer<IWindow>& window)
    {
        mPlatformBackend->InitForWindow(window);
        if (mRendererBackend->InitForWindow(window)) return true;
        mPlatformBackend->Shutdown();
        return false;
    }

    void ImGuiManager::CreateContextForWindow(const TUsePointer<IWindow>& window)
    {
        PLU_PROFILE_SCOPE("ImGuiManager::CreateContextForWindow");
        if (!window || !window->GetWindowProperties().InitImGui) return;
        if (!mPlatformBackend || !mRendererBackend) return;

        const UInt32 windowID = window->GetWindowID();
        if (HasContext(windowID)) return;

        ImFontAtlas* sharedAtlas = GetSharedFontAtlas();
        IMGUI_CHECKVERSION();
        const ScopedImGuiContext scopedContext(ImGui::GetCurrentContext());
        ImGuiContext* context = ImGui::CreateContext(sharedAtlas);
        ImGui::SetCurrentContext(context);
        ConfigureCurrentContext();

        if (!InitBackendsForCurrentContext(window)) {
            PLU_CORE_ERROR("ImGui backends refused window {}", windowID);
            ImGui::DestroyContext(context);
            return;
        }

        const float dpiScale = mPlatformBackend->GetDpiScale(window);
        ApplyImGuiEngineStyle(ImGui::GetStyle(), dpiScale);
        mWindowContexts.PushBack({windowID, window, context, dpiScale});
        TUsePointer<IWindow> contextWindow = window;
        contextWindow->SetImGuiContext(context);
        PLU_CORE_INFO("ImGui context created for window {}", windowID);
    }

    void ImGuiManager::DestroyContextForWindow(UInt32 windowID)
    {
        for (size_t i = 0; i < mWindowContexts.Size(); ++i) {
            if (mWindowContexts[i].WindowID != windowID) continue;
            DestroyContextAt(i);
            return;
        }
    }

    void ImGuiManager::DestroyContextAt(size_t index)
    {
        PLU_PROFILE_SCOPE("ImGuiManager::DestroyContext");
        WindowContext destroyed = mWindowContexts[index];
        mWindowContexts.RemoveAt(index);

        ScopedImGuiContext scopedContext(destroyed.Context);
        scopedContext.ForgetPreviousIf(destroyed.Context);
        KeepOnlyTexturesOwnedByCurrentContext();
        mRendererBackend->ShutdownForWindow(destroyed.WindowID);
        mPlatformBackend->Shutdown();
        ImGui::DestroyContext(destroyed.Context);
        if (destroyed.Window) destroyed.Window->SetImGuiContext(nullptr);
    }

    void ImGuiManager::RescaleStyleAfterDpiChange(const TUsePointer<IWindow>& window)
    {
        const float dpiScale = mPlatformBackend->GetDpiScale(window);
        for (WindowContext& windowContext : mWindowContexts) {
            if (windowContext.WindowID != window->GetWindowID()) continue;
            if (windowContext.AppliedDpiScale == dpiScale) return;
            windowContext.AppliedDpiScale = dpiScale;

            ImGuiStyle& currentStyle = ImGui::GetStyle();
            ImGuiStyle rescaledStyle;
            rescaledStyle.FontSizeBase = currentStyle.FontSizeBase;
            rescaledStyle.FontScaleMain = currentStyle.FontScaleMain;
            ApplyImGuiEngineStyle(rescaledStyle, dpiScale);
            currentStyle = rescaledStyle;
            return;
        }
    }

    bool ImGuiManager::BeginFrame(const TUsePointer<IWindow>& window)
    {
        if (!window || !window->GetImGuiContext()) return false;
        if (!HasContext(window->GetWindowID())) return false;

        PLU_PROFILE_SCOPE("ImGuiManager::BeginFrame");
        ImGui::SetCurrentContext(window->GetImGuiContext());
        RescaleStyleAfterDpiChange(window);
        mRendererBackend->DiscardDrawData(window->GetWindowID());
        mRendererBackend->NewFrame();
        mPlatformBackend->NewFrame();
        ImGui::NewFrame();
        return true;
    }

    void ImGuiManager::EndFrame(const TUsePointer<IWindow>& window)
    {
        PLU_PROFILE_SCOPE("ImGuiManager::EndFrame");
        ImGui::SetCurrentContext(FindContext(window->GetWindowID()));
        ImGui::Render();
        const bool closedDuringFrame = window->GetImGuiContext() == nullptr;
        if (closedDuringFrame) return;
        mRendererBackend->SubmitDrawData(window->GetWindowID(), window->GetImGuiContext());
    }

    void ImGuiManager::Shutdown()
    {
        while (!mWindowContexts.IsEmpty()) {
            DestroyContextAt(mWindowContexts.Size() - 1);
        }
        mRendererBackend = nullptr;
        mPlatformBackend = nullptr;
    }
}
