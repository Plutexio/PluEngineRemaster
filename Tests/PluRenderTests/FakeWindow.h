#ifndef PLU_TESTS_FAKEWINDOW_H
#define PLU_TESTS_FAKEWINDOW_H

#include "PluEngine/Platform/Window.h"

namespace PluTest
{
    class FakeWindow final : public Plu::IWindow
    {
    public:
        FakeWindow(UInt32 windowID, bool initImGui)
        {
            mWindowID = windowID;
            mProperties.InitImGui = initImGui;
        }

        void Init() override {}
        void OnUpdate(float) override {}
        void Shutdown() override {}
        bool IsRunning() override { return true; }
        int GetWidth() override { return 100; }
        int GetHeight() override { return 100; }
        IVec2 GetWindowPosition() override { return {0, 0}; }
        void SetWindowPosition(IVec2) override {}
        void Minimize() override {}
        void Maximize() override {}
        bool IsWindowMinimized() override { return false; }
        bool IsWindowMaximized() override { return false; }
        void MakeFullscreen(Plu::FullscreenType, IVec2) override {}
        Plu::FullscreenType GetFullscreenType() const override { return Plu::FullscreenType::Windowed; }
        DynamicArray<Plu::DisplayMode> GetSupportedDisplayModes() override { return {}; }
        IVec2 GetDesktopResolution() override { return {100, 100}; }
        bool HasWindowFocus() override { return true; }
        bool IsVSyncEnabled() override { return false; }
        void SetVSyncEnabled(bool) override {}
        void* GetWindowHandle() override { return nullptr; }
        void SetWindowTitle(Plu::String) override {}
        void SetCursorVisibility(bool) override {}
        void SetCursorPosition(IVec2) override {}
        IVec2 GetCursorPosition() override { return {0, 0}; }

    private:
        void Close() override {}
    };
}

#endif
