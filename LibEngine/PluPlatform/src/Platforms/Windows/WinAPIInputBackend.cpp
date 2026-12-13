//
// Created by Plutex on 6.06.2026.
//

#include "PluEngine/Platforms/Windows/WinAPIInputBackend.h"

#ifdef PLU_PLATFORM_WINDOWS

#include "PluEngine/Platforms/Windows/WindowsWindow.h"

#include <cstring>
#include <Xinput.h>
// Lower case: the Windows SDK in a Linux cross build sits on a case-sensitive file system.
#pragma comment(lib, "xinput.lib")

namespace Plu
{
    namespace
    {
        constexpr ULONGLONG kControllerProbeIntervalMs = 1000;

        bool IsVirtualKeyDown(int virtualKey)
        {
            return (GetAsyncKeyState(virtualKey) & 0x8000) != 0;
        }

        POINT GetClientCenter(HWND window)
        {
            RECT rect{};
            GetClientRect(window, &rect);
            return { (rect.right - rect.left) / 2, (rect.bottom - rect.top) / 2 };
        }
    }

    bool WinAPIInputBackend::Init()
    {
        return true;
    }

    void WinAPIInputBackend::Shutdown()
    {
        for (int i = 0; i < kMaxControllers; ++i)
            SetRumble(i, 0.0f, 0.0f);
    }

    HWND WinAPIInputBackend::GetNativeWindow() const
    {
        const TUsePointer<IWindow> window = GetWindow();
        return window ? static_cast<HWND>(window->GetWindowHandle()) : nullptr;
    }

    void WinAPIInputBackend::PollDevices()
    {
        for (int k = 0; k < static_cast<int>(Key::Count); ++k)
        {
            const int vk = KeyToVirtualKey(static_cast<Key>(k));
            TickState(mKeyboard.keys[k], vk && IsVirtualKeyDown(vk));
        }

        // GetAsyncKeyState reports physical buttons, so the user's left/right swap is applied here.
        const bool swapped = GetSystemMetrics(SM_SWAPBUTTON) != 0;
        TickState(mMouse.buttons[static_cast<int>(MouseButton::Left)],   IsVirtualKeyDown(swapped ? VK_RBUTTON : VK_LBUTTON));
        TickState(mMouse.buttons[static_cast<int>(MouseButton::Right)],  IsVirtualKeyDown(swapped ? VK_LBUTTON : VK_RBUTTON));
        TickState(mMouse.buttons[static_cast<int>(MouseButton::Middle)], IsVirtualKeyDown(VK_MBUTTON));
        TickState(mMouse.buttons[static_cast<int>(MouseButton::Extra1)], IsVirtualKeyDown(VK_XBUTTON1));
        TickState(mMouse.buttons[static_cast<int>(MouseButton::Extra2)], IsVirtualKeyDown(VK_XBUTTON2));

        const HWND window = GetNativeWindow();
        POINT pt{};
        GetCursorPos(&pt);

        if ((IsMouseCentered() || IsMouseCaptured()) && window)
        {
            POINT anchor = IsMouseCentered() ? GetClientCenter(window) : mCaptureAnchor;
            mMouse.x = static_cast<float>(anchor.x);
            mMouse.y = static_cast<float>(anchor.y);

            ClientToScreen(window, &anchor);
            mMouse.deltaX = static_cast<float>(pt.x - anchor.x);
            mMouse.deltaY = static_cast<float>(pt.y - anchor.y);
            SetCursorPos(anchor.x, anchor.y);
        }
        else
        {
            if (window) ScreenToClient(window, &pt);
            mMouse.deltaX = static_cast<float>(pt.x) - mMouse.x;
            mMouse.deltaY = static_cast<float>(pt.y) - mMouse.y;
            mMouse.x = static_cast<float>(pt.x);
            mMouse.y = static_cast<float>(pt.y);
        }

        for (DWORD i = 0; i < kMaxControllers; ++i)
            UpdateXInputController(i);
    }

    void WinAPIInputBackend::FeedMessage(UINT msg, WPARAM wParam, LPARAM)
    {
        if (msg == WM_MOUSEWHEEL)
            mMouse.scrollY += GET_WHEEL_DELTA_WPARAM(wParam) / static_cast<float>(WHEEL_DELTA);
        else if (msg == WM_MOUSEHWHEEL)
            mMouse.scrollX += GET_WHEEL_DELTA_WPARAM(wParam) / static_cast<float>(WHEEL_DELTA);
    }

    void WinAPIInputBackend::ApplyRumble(int index, float low, float high)
    {
        XINPUT_VIBRATION vib{};
        vib.wLeftMotorSpeed  = static_cast<WORD>(low  * 0xFFFF);
        vib.wRightMotorSpeed = static_cast<WORD>(high * 0xFFFF);
        XInputSetState(static_cast<DWORD>(index), &vib);
    }

    void WinAPIInputBackend::ApplyMouseCapture(bool captured)
    {
        if (captured)
        {
            GetCursorPos(&mCaptureAnchor);
            if (const HWND window = GetNativeWindow()) ScreenToClient(window, &mCaptureAnchor);
        }
        ShowCursor(!captured);
    }

    void WinAPIInputBackend::ResyncMousePosition()
    {
        const HWND window = GetNativeWindow();
        POINT pt{};
        if (IsMouseCentered() && window)
        {
            pt = GetClientCenter(window);
            POINT center = pt;
            ClientToScreen(window, &center);
            SetCursorPos(center.x, center.y);
        }
        else
        {
            GetCursorPos(&pt);
            if (window) ScreenToClient(window, &pt);
        }
        mMouse.x = static_cast<float>(pt.x);
        mMouse.y = static_cast<float>(pt.y);
    }

    void WinAPIInputBackend::UpdateXInputController(DWORD index)
    {
        XINPUT_STATE state{};
        GenericController& c = mControllers[index];

        if (!c.connected && GetTickCount64() < mNextControllerProbe[index]) return;

        if (XInputGetState(index, &state) != ERROR_SUCCESS)
        {
            c = GenericController{};
            mNextControllerProbe[index] = GetTickCount64() + kControllerProbeIntervalMs;
            return;
        }

        c.connected   = true;
        c.playerIndex = static_cast<uint8_t>(index);
        strcpy_s(c.name, sizeof(c.name), "Xbox Controller");

        const XINPUT_GAMEPAD& gp = state.Gamepad;

        auto btn = [&](WORD mask) -> bool { return (gp.wButtons & mask) != 0; };

        TickState(c.buttons[static_cast<int>(GenericButton::South)],           btn(XINPUT_GAMEPAD_A));
        TickState(c.buttons[static_cast<int>(GenericButton::East)],            btn(XINPUT_GAMEPAD_B));
        TickState(c.buttons[static_cast<int>(GenericButton::West)],            btn(XINPUT_GAMEPAD_X));
        TickState(c.buttons[static_cast<int>(GenericButton::North)],           btn(XINPUT_GAMEPAD_Y));
        TickState(c.buttons[static_cast<int>(GenericButton::LeftBumper)],      btn(XINPUT_GAMEPAD_LEFT_SHOULDER));
        TickState(c.buttons[static_cast<int>(GenericButton::RightBumper)],     btn(XINPUT_GAMEPAD_RIGHT_SHOULDER));
        TickState(c.buttons[static_cast<int>(GenericButton::LeftStickClick)],  btn(XINPUT_GAMEPAD_LEFT_THUMB));
        TickState(c.buttons[static_cast<int>(GenericButton::RightStickClick)], btn(XINPUT_GAMEPAD_RIGHT_THUMB));
        TickState(c.buttons[static_cast<int>(GenericButton::DPadUp)],          btn(XINPUT_GAMEPAD_DPAD_UP));
        TickState(c.buttons[static_cast<int>(GenericButton::DPadDown)],        btn(XINPUT_GAMEPAD_DPAD_DOWN));
        TickState(c.buttons[static_cast<int>(GenericButton::DPadLeft)],        btn(XINPUT_GAMEPAD_DPAD_LEFT));
        TickState(c.buttons[static_cast<int>(GenericButton::DPadRight)],       btn(XINPUT_GAMEPAD_DPAD_RIGHT));
        TickState(c.buttons[static_cast<int>(GenericButton::Start)],           btn(XINPUT_GAMEPAD_START));
        TickState(c.buttons[static_cast<int>(GenericButton::Select)],          btn(XINPUT_GAMEPAD_BACK));

        // Sticks: SHORT [-32768, 32767] → [-1, 1], Y flipped (up = +1)
        auto normaliseAxis = [](SHORT v) -> float {
            return v >= 0 ? v / 32767.0f : v / 32768.0f;
        };
        c.axes[0] =  normaliseAxis(gp.sThumbLX);
        c.axes[1] =  normaliseAxis(gp.sThumbLY);   // already +up in XInput
        c.axes[2] =  normaliseAxis(gp.sThumbRX);
        c.axes[3] =  normaliseAxis(gp.sThumbRY);

        c.triggers[0] = gp.bLeftTrigger  / 255.0f;
        c.triggers[1] = gp.bRightTrigger / 255.0f;
    }

    int WinAPIInputBackend::KeyToVirtualKey(Key key)
    {
        switch (key)
        {
        case Key::A: return 'A'; case Key::B: return 'B'; case Key::C: return 'C';
        case Key::D: return 'D'; case Key::E: return 'E'; case Key::F: return 'F';
        case Key::G: return 'G'; case Key::H: return 'H'; case Key::I: return 'I';
        case Key::J: return 'J'; case Key::K: return 'K'; case Key::L: return 'L';
        case Key::M: return 'M'; case Key::N: return 'N'; case Key::O: return 'O';
        case Key::P: return 'P'; case Key::Q: return 'Q'; case Key::R: return 'R';
        case Key::S: return 'S'; case Key::T: return 'T'; case Key::U: return 'U';
        case Key::V: return 'V'; case Key::W: return 'W'; case Key::X: return 'X';
        case Key::Y: return 'Y'; case Key::Z: return 'Z';
        case Key::Num0: return '0'; case Key::Num1: return '1'; case Key::Num2: return '2';
        case Key::Num3: return '3'; case Key::Num4: return '4'; case Key::Num5: return '5';
        case Key::Num6: return '6'; case Key::Num7: return '7'; case Key::Num8: return '8';
        case Key::Num9: return '9';
        case Key::Numpad0: return VK_NUMPAD0; case Key::Numpad1: return VK_NUMPAD1;
        case Key::Numpad2: return VK_NUMPAD2; case Key::Numpad3: return VK_NUMPAD3;
        case Key::Numpad4: return VK_NUMPAD4; case Key::Numpad5: return VK_NUMPAD5;
        case Key::Numpad6: return VK_NUMPAD6; case Key::Numpad7: return VK_NUMPAD7;
        case Key::Numpad8: return VK_NUMPAD8; case Key::Numpad9: return VK_NUMPAD9;
        case Key::NumpadAdd:      return VK_ADD;
        case Key::NumpadSubtract: return VK_SUBTRACT;
        case Key::NumpadMultiply: return VK_MULTIPLY;
        case Key::NumpadDivide:   return VK_DIVIDE;
        case Key::NumpadEnter:    return VK_RETURN;
        case Key::NumpadDecimal:  return VK_DECIMAL;
        case Key::NumLock:        return VK_NUMLOCK;
        case Key::F1:  return VK_F1;  case Key::F2:  return VK_F2;
        case Key::F3:  return VK_F3;  case Key::F4:  return VK_F4;
        case Key::F5:  return VK_F5;  case Key::F6:  return VK_F6;
        case Key::F7:  return VK_F7;  case Key::F8:  return VK_F8;
        case Key::F9:  return VK_F9;  case Key::F10: return VK_F10;
        case Key::F11: return VK_F11; case Key::F12: return VK_F12;
        case Key::LeftShift:  return VK_LSHIFT;  case Key::RightShift: return VK_RSHIFT;
        case Key::LeftCtrl:   return VK_LCONTROL; case Key::RightCtrl: return VK_RCONTROL;
        case Key::LeftAlt:    return VK_LMENU;   case Key::RightAlt:   return VK_RMENU;
        case Key::LeftSuper:  return VK_LWIN;    case Key::RightSuper: return VK_RWIN;
        case Key::Up:       return VK_UP;       case Key::Down:     return VK_DOWN;
        case Key::Left:     return VK_LEFT;     case Key::Right:    return VK_RIGHT;
        case Key::Home:     return VK_HOME;     case Key::End:      return VK_END;
        case Key::PageUp:   return VK_PRIOR;    case Key::PageDown: return VK_NEXT;
        case Key::Insert:   return VK_INSERT;   case Key::Delete:   return VK_DELETE;
        case Key::Enter:       return VK_RETURN;
        case Key::Backspace:   return VK_BACK;
        case Key::Tab:         return VK_TAB;
        case Key::Space:       return VK_SPACE;
        case Key::Escape:      return VK_ESCAPE;
        case Key::CapsLock:    return VK_CAPITAL;
        case Key::ScrollLock:  return VK_SCROLL;
        case Key::PrintScreen: return VK_SNAPSHOT;
        case Key::Pause:       return VK_PAUSE;
        case Key::Comma:        return VK_OEM_COMMA;
        case Key::Period:       return VK_OEM_PERIOD;
        case Key::Slash:        return VK_OEM_2;
        case Key::Backslash:    return VK_OEM_5;
        case Key::Semicolon:    return VK_OEM_1;
        case Key::Apostrophe:   return VK_OEM_7;
        case Key::GraveAccent:  return VK_OEM_3;
        case Key::LeftBracket:  return VK_OEM_4;
        case Key::RightBracket: return VK_OEM_6;
        case Key::Minus:        return VK_OEM_MINUS;
        case Key::Equal:        return VK_OEM_PLUS;
        default: return 0;
        }
    }
}

#endif
