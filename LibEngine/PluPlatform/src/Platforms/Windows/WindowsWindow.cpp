//
// Created by Plutex on 31.12.2025.
//

#include "PluEngine/Platforms/Windows/WindowsWindow.h"

#include "PluBase/Log.h"

#ifdef PLU_PLATFORM_WINDOWS


#include <atomic>
#include <dwmapi.h>
#include <windowsx.h>
#include <ole2.h>
#include <shellapi.h>

#include "imgui.h"
#include "imgui_internal.h"
#include "PluEngine/Platforms/Windows/WinAPIInputBackend.h"
#include "PluEngine/Timer.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandlerEx(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam, ImGuiIO& io);

namespace Plu {

    HashMap<uintptr_t, WindowsWindow*> windows;

    // OLE drag & drop target - gives us drag-enter/leave hover notifications in addition to the
    // actual drop, mirroring SDL_EVENT_DROP_BEGIN/DROP_FILE/DROP_COMPLETE on the SDL platform.
    class WinDropTarget : public IDropTarget
    {
    public:
        explicit WinDropTarget(WindowsWindow* owner) : mOwner(owner) {}

        HRESULT __stdcall QueryInterface(REFIID riid, void** ppvObject) override
        {
            if (riid == IID_IUnknown || riid == IID_IDropTarget)
            {
                *ppvObject = static_cast<IDropTarget*>(this);
                AddRef();
                return S_OK;
            }
            *ppvObject = nullptr;
            return E_NOINTERFACE;
        }

        ULONG __stdcall AddRef() override
        {
            return ++mRefCount;
        }

        ULONG __stdcall Release() override
        {
            ULONG count = --mRefCount;
            if (count == 0) delete this;
            return count;
        }

        HRESULT __stdcall DragEnter(IDataObject* dataObject, DWORD keyState, POINTL pt, DWORD* effect) override
        {
            *effect = DROPEFFECT_COPY;
            mOwner->DispatchEvent("FileDragEntered", nullptr);
            return S_OK;
        }

        HRESULT __stdcall DragOver(DWORD keyState, POINTL pt, DWORD* effect) override
        {
            *effect = DROPEFFECT_COPY;
            return S_OK;
        }

        HRESULT __stdcall DragLeave() override
        {
            mOwner->DispatchEvent("FileDragEnded", nullptr);
            return S_OK;
        }

        HRESULT __stdcall Drop(IDataObject* dataObject, DWORD keyState, POINTL pt, DWORD* effect) override
        {
            *effect = DROPEFFECT_COPY;

            FORMATETC format = { CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
            STGMEDIUM medium;
            if (SUCCEEDED(dataObject->GetData(&format, &medium)))
            {
                HDROP hDrop = static_cast<HDROP>(GlobalLock(medium.hGlobal));
                if (hDrop)
                {
                    UINT fileCount = DragQueryFileW(hDrop, 0xFFFFFFFF, nullptr, 0);
                    for (UINT i = 0; i < fileCount; ++i)
                    {
                        const UINT pathLength = DragQueryFileW(hDrop, i, nullptr, 0);
                        DynamicArray<wchar_t> widePath;
                        widePath.Resize(pathLength + 1);
                        DragQueryFileW(hDrop, i, widePath.Data(), pathLength + 1);

                        Path droppedPath(StringW(widePath.Data()).ToNarrow());
                        mOwner->DispatchEvent("FileDropped", &droppedPath);
                        PLU_CORE_TRACE("Drop File, {}", droppedPath.CStr());
                    }
                    GlobalUnlock(medium.hGlobal);
                }
                ReleaseStgMedium(&medium);
            }

            // No separate WM/OLE "drop complete" notification exists - ending the hover state here
            // mirrors SDL's DROP_COMPLETE, which fires right after the DROP_FILE batch.
            mOwner->DispatchEvent("FileDragEnded", nullptr);
            return S_OK;
        }

    private:
        WindowsWindow* mOwner;
        ULONG mRefCount = 1;
    };

    void RegisterCreatedWindow(HWND hwnd, LPARAM createParams)
    {
        const auto* createInfo = reinterpret_cast<const CREATESTRUCTW*>(createParams);
        auto* window = static_cast<WindowsWindow*>(createInfo->lpCreateParams);
        windows[reinterpret_cast<uintptr_t>(hwnd)] = window;
        window->HandleCreated(hwnd);
    }

    LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
        if (uMsg == WM_NCCREATE) RegisterCreatedWindow(hwnd, lParam);

        WindowsWindow** windowFind = windows.Find(reinterpret_cast<uintptr_t>(hwnd));
        const bool notCreatedYet = windowFind == nullptr;
        if (notCreatedYet) return DefWindowProcW(hwnd, uMsg, wParam, lParam);
        WindowsWindow* window = *windowFind;
        // The ImGui context is created after Init(), but WndProc already gets messages during
        // Init (SetWindowPos/ShowWindow) — hence the null check.
        if (window->UpdateImGui && window->GetImGuiContext())
        {
            if (LRESULT imgui = ImGui_ImplWin32_WndProcHandlerEx(hwnd, uMsg, wParam, lParam, window->GetImGuiContext()->IO))
            {
                return imgui;
            }
        }
        if (window->HasWindowFocus() && window->mApplicationInfo && window->mApplicationInfo->AppInputBackend)
            DynamicCast<WinAPIInputBackend>(window->mApplicationInfo->AppInputBackend)->FeedMessage(uMsg, wParam, lParam);
        switch (uMsg) {
        case WM_CLOSE:
            // Deferred: don't close here. The app may want to confirm (unsaved assets) before
            // actually closing - see Application::Run()'s subscription and Close() below, which
            // is what actually flips mIsRunning. Mirrors SDL_EVENT_WINDOW_CLOSE_REQUESTED.
            window->DispatchEvent("WindowCloseRequested", nullptr);
            return 0;
        case WM_SIZE:
            if (wParam == SIZE_MINIMIZED) window->HandleMinimized();
            else window->HandleClientSize(LOWORD(lParam), HIWORD(lParam));
            break;
        case WM_ENTERSIZEMOVE:
            window->HandleSizeMoveLoopStarted();
            break;
        case WM_EXITSIZEMOVE:
            window->HandleSizeMoveLoopEnded();
            break;
        case WM_DPICHANGED:
            window->HandleDpiChanged(*reinterpret_cast<const RECT*>(lParam));
            return 0;
        case WM_NCHITTEST:
            return window->HitTest(wParam, lParam);
        case WM_CREATE:
            SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
            return 0;

        case WM_NCPAINT:
            return window->mProperties.Borderless ? 0 : DefWindowProcW(hwnd, uMsg, wParam, lParam);

        case WM_NCCALCSIZE:
            if (wParam == TRUE && window->mProperties.Borderless)
            {
                if (IsMaximized(hwnd))
                {
                    MONITORINFO mi = { sizeof(mi) };
                    GetMonitorInfo(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi);
                    reinterpret_cast<NCCALCSIZE_PARAMS*>(lParam)->rgrc[0] = mi.rcWork;
                }
                return 0;
            }
            break;

        case WM_ACTIVATE:
            SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
            return 0;

        case WM_NCACTIVATE:
            {
                constexpr LPARAM skipFrameRepaint = -1;
                return DefWindowProcW(hwnd, uMsg, wParam, window->mProperties.Borderless ? skipFrameRepaint : lParam);
            }

        case WM_GETMINMAXINFO:
            {
                // Bez tego WS_POPUP maksymalizuje się na cały ekran (pod pasek zadań)
                LPMINMAXINFO lpMMI = reinterpret_cast<LPMINMAXINFO>(lParam);
                HMONITOR hMonitor = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
                MONITORINFO mi = { sizeof(mi) };
                GetMonitorInfo(hMonitor, &mi);

                // Pozycja i rozmiar zmaksymalizowanego okna = obszar roboczy monitora
                lpMMI->ptMaxPosition.x = mi.rcWork.left - mi.rcMonitor.left;
                lpMMI->ptMaxPosition.y = mi.rcWork.top  - mi.rcMonitor.top;
                lpMMI->ptMaxSize.x     = mi.rcWork.right  - mi.rcWork.left;
                lpMMI->ptMaxSize.y     = mi.rcWork.bottom - mi.rcWork.top;
                return 0;
            }
        case WM_SETFOCUS:
            window->mHasFocus = true;
            break;
        case WM_KILLFOCUS:
            window->mHasFocus = false;
            break;
        }
        return DefWindowProcW(hwnd, uMsg, wParam, lParam);
    }

    WindowsWindow::WindowsWindow() = default;

    WindowsWindow::~WindowsWindow()
    {
        Shutdown();
    }

    void WindowsWindow::HandleCreated(HWND handle)
    {
        mHandle = handle;
    }

    void WindowsWindow::HandleClientSize(int width, int height)
    {
        const bool sizeChanged = mProperties.Width != width || mProperties.Height != height;
        const bool restoredFromMinimized = mWasMinimized;
        mWasMinimized = false;
        if (!sizeChanged && !restoredFromMinimized) return;

        mProperties.Width = width;
        mProperties.Height = height;
        if (mInSizeMoveLoop) mResizedDuringSizeMoveLoop = true;
        else DispatchEvent("WindowResized", nullptr);
    }

    void WindowsWindow::HandleMinimized()
    {
        mWasMinimized = true;
    }

    void WindowsWindow::HandleSizeMoveLoopStarted()
    {
        mInSizeMoveLoop = true;
        mResizedDuringSizeMoveLoop = false;
    }

    void WindowsWindow::HandleSizeMoveLoopEnded()
    {
        mInSizeMoveLoop = false;
        if (!mResizedDuringSizeMoveLoop) return;
        mResizedDuringSizeMoveLoop = false;
        DispatchEvent("WindowResized", nullptr);
    }

    void WindowsWindow::HandleDpiChanged(const RECT& suggestedWindowRect)
    {
        SetWindowPos(mHandle, nullptr, suggestedWindowRect.left, suggestedWindowRect.top,
                     suggestedWindowRect.right - suggestedWindowRect.left,
                     suggestedWindowRect.bottom - suggestedWindowRect.top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
    }

    LRESULT WindowsWindow::HitTest(WPARAM wParam, LPARAM lParam) const
    {
        if (!mProperties.Borderless)
        {
            const LRESULT nativeFrameHit = DefWindowProcW(mHandle, WM_NCHITTEST, wParam, lParam);
            if (nativeFrameHit != HTCLIENT) return nativeFrameHit;
        }
        if (ImGuiItemHovered) return HTCLIENT;
        if (mFullscreenType != FullscreenType::Windowed) return HTCLIENT;

        POINT cursor = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        ScreenToClient(mHandle, &cursor);
        RECT client = {};
        GetClientRect(mHandle, &client);

        if (mProperties.Resizable)
        {
            constexpr int resizeBorder = 8;
            const bool onLeft = cursor.x < resizeBorder;
            const bool onRight = cursor.x > client.right - resizeBorder;
            const bool onTop = cursor.y < resizeBorder;
            const bool onBottom = cursor.y > client.bottom - resizeBorder;

            if (onTop) return onLeft ? HTTOPLEFT : onRight ? HTTOPRIGHT : HTTOP;
            if (onBottom) return onLeft ? HTBOTTOMLEFT : onRight ? HTBOTTOMRIGHT : HTBOTTOM;
            if (onLeft) return HTLEFT;
            if (onRight) return HTRIGHT;
        }

        constexpr int titlebarHeight = 32;
        return cursor.y < titlebarHeight ? HTCAPTION : HTCLIENT;
    }

    void WindowsWindow::Close()
    {
        mIsRunning = false;
        DispatchEvent("WindowClosed", &mWindowID);
        PostQuitMessage(0);
    }

    void WindowsWindow::Maximize()
    {
        ShowWindow(static_cast<HWND>(mHandle), SW_MAXIMIZE);
    }

    void WindowsWindow::Minimize()
    {
        ShowWindow(static_cast<HWND>(mHandle), SW_MINIMIZE);
    }


    // ChangeDisplaySettingsEx/EnumDisplaySettings operują na monitorze (szDevice), nie na oknie.
    static bool GetMonitorDevice(HWND hwnd, MONITORINFOEXA& outInfo)
    {
        outInfo.cbSize = sizeof(MONITORINFOEXA);
        return GetMonitorInfoA(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST),
                               reinterpret_cast<LPMONITORINFO>(&outInfo));
    }

    void WindowsWindow::MakeFullscreen(FullscreenType type, IVec2 resolution)
    {
        MONITORINFOEXA monitor;
        if (!GetMonitorDevice(mHandle, monitor))
        {
            PLU_CORE_ERROR("GetMonitorInfo failed - cannot change fullscreen mode");
            return;
        }

        if (type == FullscreenType::Windowed)
        {
            // nullptr = powrót do trybu zapisanego w rejestrze (pulpitu).
            ChangeDisplaySettingsExA(monitor.szDevice, nullptr, nullptr, 0, nullptr);
            if (mWindowedStyle != 0)
            {
                SetWindowLong(mHandle, GWL_STYLE, mWindowedStyle);
                SetWindowPlacement(mHandle, &mWindowedPlacement);
                SetWindowPos(mHandle, nullptr, 0, 0, 0, 0,
                             SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
            }
            mFullscreenType = type;
            return;
        }

        // Zapamiętujemy tylko przy wyjściu z Windowed - inaczej przełączenie
        // Fullscreen -> BorderlessWindow nadpisałoby stan okna geometrią monitora.
        if (mFullscreenType == FullscreenType::Windowed)
        {
            mWindowedStyle = GetWindowLong(mHandle, GWL_STYLE);
            mWindowedPlacement.length = sizeof(WINDOWPLACEMENT);
            GetWindowPlacement(mHandle, &mWindowedPlacement);
        }

        if (type == FullscreenType::Fullscreen)
        {
            IVec2 target = resolution;
            if (target.x <= 0 || target.y <= 0) target = GetDesktopResolution();

            DEVMODEA mode = {};
            mode.dmSize = sizeof(DEVMODEA);
            mode.dmPelsWidth = target.x;
            mode.dmPelsHeight = target.y;
            mode.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT;

            const LONG result = ChangeDisplaySettingsExA(monitor.szDevice, &mode, nullptr, CDS_FULLSCREEN, nullptr);
            if (result != DISP_CHANGE_SUCCESSFUL)
            {
                PLU_CORE_ERROR("ChangeDisplaySettings to {}x{} failed ({})", target.x, target.y, result);
                return;
            }
            // Zmiana trybu przesuwa granice monitora - rcMonitor sprzed niej jest już nieaktualny.
            GetMonitorDevice(mHandle, monitor);
        }
        else
        {
            ChangeDisplaySettingsExA(monitor.szDevice, nullptr, nullptr, 0, nullptr);
        }

        const RECT& rc = monitor.rcMonitor;
        // WS_POPUP = brak ramki i paska tytułu; WS_VISIBLE, żeby SetWindowLong nie ukrył okna.
        SetWindowLong(mHandle, GWL_STYLE, WS_POPUP | WS_VISIBLE);
        SetWindowPos(mHandle, HWND_TOP, rc.left, rc.top,
                     rc.right - rc.left, rc.bottom - rc.top, SWP_FRAMECHANGED);
        mFullscreenType = type;
    }

    FullscreenType WindowsWindow::GetFullscreenType() const
    {
        return mFullscreenType;
    }

    DynamicArray<DisplayMode> WindowsWindow::GetSupportedDisplayModes()
    {
        DynamicArray<DisplayMode> modes;

        MONITORINFOEXA monitor;
        if (!GetMonitorDevice(mHandle, monitor)) return modes;

        DEVMODEA mode = {};
        mode.dmSize = sizeof(DEVMODEA);
        for (DWORD i = 0; EnumDisplaySettingsA(monitor.szDevice, i, &mode); ++i)
        {
            // Lower bit depths are the same resolutions over again - the swapchain is 32 bpp anyway.
            if (mode.dmBitsPerPel != 32) continue;
            modes.PushBack({static_cast<int>(mode.dmPelsWidth),
                            static_cast<int>(mode.dmPelsHeight),
                            static_cast<float>(mode.dmDisplayFrequency)});
        }

        modes.Sort([](const DisplayMode& a, const DisplayMode& b) {
            if (a.Width != b.Width) return a.Width < b.Width;
            if (a.Height != b.Height) return a.Height < b.Height;
            return a.RefreshRate < b.RefreshRate;
        });

        // EnumDisplaySettings powtarza ten sam tryb dla wariantów, których nie rozróżniamy
        // (interlaced, orientacja) - po sortowaniu duplikaty stoją obok siebie.
        DynamicArray<DisplayMode> unique;
        unique.Reserve(modes.Size());
        for (const DisplayMode& m : modes)
        {
            if (!unique.IsEmpty())
            {
                const DisplayMode& last = unique[unique.Size() - 1];
                if (last.Width == m.Width && last.Height == m.Height && last.RefreshRate == m.RefreshRate) continue;
            }
            unique.PushBack(m);
        }
        return unique;
    }

    IVec2 WindowsWindow::GetDesktopResolution()
    {
        MONITORINFOEXA monitor;
        if (!GetMonitorDevice(mHandle, monitor)) return {0, 0};

        // REGISTRY, nie CURRENT: po wejściu w wyłączny fullscreen (CDS_FULLSCREEN nie zapisuje się
        // do rejestru) CURRENT zwróciłby rozdzielczość fullscreena zamiast tej pulpitu.
        DEVMODEA mode = {};
        mode.dmSize = sizeof(DEVMODEA);
        if (!EnumDisplaySettingsA(monitor.szDevice, ENUM_REGISTRY_SETTINGS, &mode)) return {0, 0};
        return {static_cast<int>(mode.dmPelsWidth), static_cast<int>(mode.dmPelsHeight)};
    }

    void* WindowsWindow::GetWindowHandle()
    {
        return mHandle;
    }

    bool WindowsWindow::HasWindowFocus()
    {
        return mHasFocus;
    }

    bool WindowsWindow::IsVSyncEnabled()
    {
        return mVSyncEnabled;
    }

    void WindowsWindow::SetVSyncEnabled(bool enable)
    {
        mVSyncEnabled = enable;
    }

    void WindowsWindow::SetWindowTitle(String title)
    {
        SetWindowTextW(mHandle, title.ToWide().CStr());
    }

    void WindowsWindow::SetCursorVisibility(bool visible)
    {
        // ShowCursor keeps an internal counter, not a boolean state - the cursor is shown
        // only while the count is >= 0. Pump it until it reflects the state we want so
        // repeated/unbalanced calls (entering/exiting PIE, F8) stay idempotent.
        if (visible)
        {
            while (ShowCursor(TRUE) < 0) {}
            ClipCursor(nullptr);
        } else
        {
            while (ShowCursor(FALSE) >= 0) {}
            RECT rect;
            GetWindowRect(mHandle, &rect);
            ClipCursor(&rect);
        }
    }

    IVec2 WindowsWindow::GetCursorPosition()
    {
        POINT p;
        GetCursorPos(&p);
        ScreenToClient(mHandle, &p);
        return IVec2(p.x, p.y);
    }

    void WindowsWindow::SetCursorPosition(IVec2 pos)
    {
        POINT onScreen = { pos.x, pos.y };
        ClientToScreen(mHandle, &onScreen);
        SetCursorPos(onScreen.x, onScreen.y);
        // Keep the input backend's baseline in sync with this warp, otherwise its frame-to-frame
        // absolute-position delta counts the warp as real mouse movement next frame - the
        // drag-look "snap back". SDL avoids this via relative-motion state; WinAPI diffs positions.
        if (mApplicationInfo && mApplicationInfo->AppInputBackend)
        {
            mApplicationInfo->AppInputBackend->ResyncMousePosition();
        }
    }

    bool WindowsWindow::IsRunning()
    {
        return mIsRunning;
    }

    int WindowsWindow::GetWidth()
    {
        RECT rect = {};
        GetClientRect(static_cast<HWND>(mHandle), &rect);
        return rect.right - rect.left;
    }

    int WindowsWindow::GetHeight()
    {
        RECT rect = {};
        GetClientRect(static_cast<HWND>(mHandle), &rect);
        return rect.bottom - rect.top;
    }

    IVec2 WindowsWindow::GetWindowPosition()
    {
        RECT rect;
        GetWindowRect(mHandle, &rect);
        return {rect.left, rect.top};
    }

    void WindowsWindow::SetWindowPosition(IVec2 position)
    {
        SetWindowPos(mHandle, nullptr, position.x, position.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
    }


    bool WindowsWindow::IsWindowMaximized()
    {
        return IsZoomed(static_cast<HWND>(mHandle));
    }

    bool WindowsWindow::IsWindowMinimized()
    {
        return IsIconic(static_cast<HWND>(mHandle));
    }


    static constexpr const wchar_t* kWindowClassName = L"EngineWindowClass";
    static constexpr DWORD kExtendedStyle = WS_EX_APPWINDOW;

    static HICON LoadAppIcon(int widthMetric, int heightMetric)
    {
        constexpr int kAppIconResourceId = 1;
        const HINSTANCE exeInstance = GetModuleHandleW(nullptr);
        return static_cast<HICON>(LoadImageW(exeInstance, MAKEINTRESOURCEW(kAppIconResourceId), IMAGE_ICON,
                                             GetSystemMetrics(widthMetric), GetSystemMetrics(heightMetric), LR_SHARED));
    }

    static bool EnsureWindowClassRegistered()
    {
        const HINSTANCE exeInstance = GetModuleHandleW(nullptr);
        WNDCLASSEXW windowClass = {};
        windowClass.cbSize = sizeof(windowClass);
        if (GetClassInfoExW(exeInstance, kWindowClassName, &windowClass)) return true;

        windowClass = {};
        windowClass.cbSize = sizeof(windowClass);
        windowClass.lpfnWndProc = WindowProc;
        windowClass.hInstance = exeInstance;
        windowClass.lpszClassName = kWindowClassName;
        windowClass.hIcon = LoadAppIcon(SM_CXICON, SM_CYICON);
        windowClass.hIconSm = LoadAppIcon(SM_CXSMICON, SM_CYSMICON);
        return RegisterClassExW(&windowClass) != 0;
    }

    DWORD WindowsWindow::GetInitialStyle() const
    {
        constexpr DWORD resizeStyles = WS_THICKFRAME | WS_MAXIMIZEBOX;
        return mProperties.Resizable ? WS_OVERLAPPEDWINDOW : WS_OVERLAPPEDWINDOW & ~resizeStyles;
    }

    static bool IsOnAnyMonitor(IVec2 position, int width, int height)
    {
        const RECT windowRect = { position.x, position.y, position.x + width, position.y + height };
        return MonitorFromRect(&windowRect, MONITOR_DEFAULTTONULL) != nullptr;
    }

    static IVec2 CenteredOnMonitor(HWND window, int width, int height)
    {
        MONITORINFO monitor = { sizeof(monitor) };
        GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTOPRIMARY), &monitor);
        const RECT& work = monitor.rcWork;
        return { work.left + (work.right - work.left - width) / 2, work.top + (work.bottom - work.top - height) / 2 };
    }

    void WindowsWindow::ApplyInitialGeometry(const WindowProperties& requested)
    {
        const bool centerRequested = requested.Position == IVec2(-1, -1);
        const bool usePosition = !centerRequested && IsOnAnyMonitor(requested.Position, requested.Width, requested.Height);
        if (usePosition) SetWindowPosition(requested.Position);

        RECT outer = { 0, 0, requested.Width, requested.Height };
        if (!requested.Borderless)
        {
            AdjustWindowRectExForDpi(&outer, GetInitialStyle(), FALSE, kExtendedStyle, GetDpiForWindow(mHandle));
        }
        const int outerWidth = outer.right - outer.left;
        const int outerHeight = outer.bottom - outer.top;
        const IVec2 position = usePosition ? requested.Position : CenteredOnMonitor(mHandle, outerWidth, outerHeight);
        SetWindowPos(mHandle, nullptr, position.x, position.y, outerWidth, outerHeight,
                     SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }

    void WindowsWindow::Init()
    {
        PLU_PROFILE_SCOPE("WindowsWindow::Init");
        if (!EnsureWindowClassRegistered())
        {
            PLU_CORE_ERROR("RegisterClassEx failed: {}", GetLastError());
            return;
        }

        const WindowProperties requested = mProperties;
        mHandle = CreateWindowExW(
            kExtendedStyle,
            kWindowClassName,
            requested.Title.ToWide().CStr(),
            GetInitialStyle(),
            CW_USEDEFAULT, CW_USEDEFAULT,
            requested.Width, requested.Height,
            nullptr, nullptr, GetModuleHandleW(nullptr), this
        );
        if (!mHandle)
        {
            PLU_CORE_ERROR("CreateWindowEx failed: {}", GetLastError());
            return;
        }

        ApplyInitialGeometry(requested);
        EnableFileDrop();
        mIsRunning = true;
        PLU_CORE_INFO("New Window created with engine ID {}", mWindowID);

        ShowWindow(mHandle, SW_SHOW);
        mHasFocus = GetForegroundWindow() == mHandle;
    }

    void WindowsWindow::EnableFileDrop()
    {
        OleInitialize(nullptr);
        mDropTarget = new WinDropTarget(this);
        RegisterDragDrop(mHandle, mDropTarget);
    }

    void WindowsWindow::DisableFileDrop()
    {
        if (!mDropTarget) return;
        RevokeDragDrop(mHandle);
        static_cast<WinDropTarget*>(mDropTarget)->Release();
        mDropTarget = nullptr;
        OleUninitialize();
    }

    void WindowsWindow::OnUpdate(float deltaTime)
    {
        // Messages are pumped for every window at once by WindowsPlatform::PollEvents.
    }

    void WindowsWindow::Shutdown()
    {
        if (!mHandle) return;
        DisableFileDrop();
        DestroyWindow(mHandle);
        windows.Remove(reinterpret_cast<uintptr_t>(mHandle));
        mHandle = nullptr;
    }
} // namespace Engine

#endif
