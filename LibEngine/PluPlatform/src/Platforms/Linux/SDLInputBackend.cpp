//
// Created by Plutex on 11/29/26.
//

#include "PluEngine/Platforms/Linux/SDLInputBackend.h"

#ifdef PLU_PLATFORM_LINUX

#include "PluEngine/Timer.h"

namespace Plu
{
    bool SDLInputBackend::Init()
    {
        PLU_PROFILE_SCOPE("SDLInputBackend::Init");
        PLU_CORE_TRACE("Init SDL Input Backend");

        SDL_SetGamepadEventsEnabled(true);

        int count = 0;
        if (SDL_JoystickID* ids = SDL_GetGamepads(&count))
        {
            for (int i = 0; i < count && i < kMaxControllers; ++i)
                OpenController(ids[i]);
            SDL_free(ids);
        }

        return true;
    }

    void SDLInputBackend::Shutdown()
    {
        for (int i = 0; i < kMaxControllers; ++i)
            CloseController(i);
    }

    void SDLInputBackend::PollDevices()
    {
        int numKeys = 0;
        const bool* sdlKeys = SDL_GetKeyboardState(&numKeys);

        for (int k = 0; k < static_cast<int>(Key::Count); ++k)
        {
            const SDL_Scancode sc = KeyToScancode(static_cast<Key>(k));
            TickState(mKeyboard.keys[k], sc != SDL_SCANCODE_UNKNOWN && sc < numKeys && sdlKeys[sc]);
        }

        const SDL_MouseButtonFlags mask = SDL_GetMouseState(&mMouse.x, &mMouse.y);
        SDL_GetRelativeMouseState(&mMouse.deltaX, &mMouse.deltaY);

        if (SDL_Window* window = GetRelativeModeWindow())
        {
            SDL_WarpMouseInWindow(window, mCaptureAnchor.x, mCaptureAnchor.y);
            mMouse.x = mCaptureAnchor.x;
            mMouse.y = mCaptureAnchor.y;
        }

        TickState(mMouse.buttons[static_cast<int>(MouseButton::Left)],   (mask & SDL_BUTTON_LMASK) != 0);
        TickState(mMouse.buttons[static_cast<int>(MouseButton::Right)],  (mask & SDL_BUTTON_RMASK) != 0);
        TickState(mMouse.buttons[static_cast<int>(MouseButton::Middle)], (mask & SDL_BUTTON_MMASK) != 0);
        TickState(mMouse.buttons[static_cast<int>(MouseButton::Extra1)], (mask & SDL_BUTTON_X1MASK) != 0);
        TickState(mMouse.buttons[static_cast<int>(MouseButton::Extra2)], (mask & SDL_BUTTON_X2MASK) != 0);

        for (int i = 0; i < kMaxControllers; ++i)
            UpdateController(i);
    }

    void SDLInputBackend::FeedEvent(const SDL_Event& e)
    {
        switch (e.type)
        {
        case SDL_EVENT_MOUSE_WHEEL:
            mMouse.scrollX += e.wheel.x;
            mMouse.scrollY += e.wheel.y;
            break;

        case SDL_EVENT_GAMEPAD_ADDED:
            // In SDL3 gdevice.which is the joystick instance ID (not a device index).
            OpenController(e.gdevice.which);
            break;

        case SDL_EVENT_GAMEPAD_REMOVED:
        {
            int slot = InstanceIDToSlot(e.gdevice.which);
            if (slot >= 0) CloseController(slot);
            break;
        }
        default:
            break;
        }
    }

    void SDLInputBackend::ApplyRumble(int index, float low, float high)
    {
        if (!mSDLControllers[index]) return;

        SDL_RumbleGamepad(mSDLControllers[index], static_cast<Uint16>(low * 0xFFFF), static_cast<Uint16>(high * 0xFFFF), 0);
    }

    void SDLInputBackend::ApplyMouseCapture(bool captured)
    {
        if (!captured)
        {
            if (SDL_Window* window = SDL_GetWindowFromID(mCapturedWindowID))
                SDL_SetWindowRelativeMouseMode(window, false);
            mCapturedWindowID = 0;
            return;
        }

        // Relative mode is per window: apply it to the one the player is interacting with.
        SDL_Window* window = SDL_GetMouseFocus();
        if (!window) window = SDL_GetKeyboardFocus();
        if (!window) return;

        SDL_GetMouseState(&mCaptureAnchor.x, &mCaptureAnchor.y);
        mCapturedWindowID = SDL_GetWindowID(window);
        SDL_SetWindowRelativeMouseMode(window, true);
    }

    SDL_Window* SDLInputBackend::GetRelativeModeWindow() const
    {
        SDL_Window* window = SDL_GetWindowFromID(mCapturedWindowID);
        if (!window || !SDL_GetWindowRelativeMouseMode(window) || SDL_GetKeyboardFocus() != window)
            return nullptr;
        return window;
    }

    void SDLInputBackend::ResyncMousePosition()
    {
        // SDL accumulates relative motion between reads, also while we are not reading it.
        SDL_GetRelativeMouseState(nullptr, nullptr);
    }

    void SDLInputBackend::OpenController(SDL_JoystickID instanceId)
    {
        // SDL also announces the gamepads Init() has already opened.
        if (!SDL_IsGamepad(instanceId) || InstanceIDToSlot(instanceId) >= 0) return;

        SDL_Gamepad* gc = SDL_OpenGamepad(instanceId);
        if (!gc) return;

        for (int slot = 0; slot < kMaxControllers; ++slot)
        {
            if (!mSDLControllers[slot])
            {
                mSDLControllers[slot] = gc;
                mControllers[slot].connected    = true;
                mControllers[slot].playerIndex  = static_cast<uint8_t>(slot);

                const char* name = SDL_GetGamepadName(gc);
                if (name)
                    SDL_strlcpy(mControllers[slot].name, name,
                                sizeof(mControllers[slot].name));
                return;
            }
        }
        SDL_CloseGamepad(gc);
    }

    void SDLInputBackend::CloseController(int slot)
    {
        if (mSDLControllers[slot])
        {
            SDL_CloseGamepad(mSDLControllers[slot]);
            mSDLControllers[slot] = nullptr;
        }
        mControllers[slot] = GenericController{};
    }

    int SDLInputBackend::InstanceIDToSlot(SDL_JoystickID id) const
    {
        for (int i = 0; i < kMaxControllers; ++i)
        {
            if (!mSDLControllers[i]) continue;
            if (SDL_GetGamepadID(mSDLControllers[i]) == id)
                return i;
        }
        return -1;
    }

    void SDLInputBackend::UpdateController(int slot)
    {
        SDL_Gamepad* gc = mSDLControllers[slot];
        GenericController&  c  = mControllers[slot];

        if (!gc) { c.connected = false; return; }

        c.connected = true;

        auto btn = [&](SDL_GamepadButton b) -> bool {
            return SDL_GetGamepadButton(gc, b);
        };

        TickState(c.buttons[static_cast<int>(GenericButton::South)],          btn(SDL_GAMEPAD_BUTTON_SOUTH));
        TickState(c.buttons[static_cast<int>(GenericButton::East)],           btn(SDL_GAMEPAD_BUTTON_EAST));
        TickState(c.buttons[static_cast<int>(GenericButton::West)],           btn(SDL_GAMEPAD_BUTTON_WEST));
        TickState(c.buttons[static_cast<int>(GenericButton::North)],          btn(SDL_GAMEPAD_BUTTON_NORTH));
        TickState(c.buttons[static_cast<int>(GenericButton::LeftBumper)],     btn(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER));
        TickState(c.buttons[static_cast<int>(GenericButton::RightBumper)],    btn(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER));
        TickState(c.buttons[static_cast<int>(GenericButton::LeftStickClick)], btn(SDL_GAMEPAD_BUTTON_LEFT_STICK));
        TickState(c.buttons[static_cast<int>(GenericButton::RightStickClick)],btn(SDL_GAMEPAD_BUTTON_RIGHT_STICK));
        TickState(c.buttons[static_cast<int>(GenericButton::DPadUp)],         btn(SDL_GAMEPAD_BUTTON_DPAD_UP));
        TickState(c.buttons[static_cast<int>(GenericButton::DPadDown)],       btn(SDL_GAMEPAD_BUTTON_DPAD_DOWN));
        TickState(c.buttons[static_cast<int>(GenericButton::DPadLeft)],       btn(SDL_GAMEPAD_BUTTON_DPAD_LEFT));
        TickState(c.buttons[static_cast<int>(GenericButton::DPadRight)],      btn(SDL_GAMEPAD_BUTTON_DPAD_RIGHT));
        TickState(c.buttons[static_cast<int>(GenericButton::Start)],          btn(SDL_GAMEPAD_BUTTON_START));
        TickState(c.buttons[static_cast<int>(GenericButton::Select)],         btn(SDL_GAMEPAD_BUTTON_BACK));
        TickState(c.buttons[static_cast<int>(GenericButton::Home)],           btn(SDL_GAMEPAD_BUTTON_GUIDE));

        auto axis = [&](SDL_GamepadAxis a) -> float {
            Sint16 raw = SDL_GetGamepadAxis(gc, a);
            return raw >= 0 ? raw / 32767.0f : raw / 32768.0f;
        };

        c.axes[0] =  axis(SDL_GAMEPAD_AXIS_LEFTX);
        c.axes[1] = -axis(SDL_GAMEPAD_AXIS_LEFTY);   // flip Y: up = +1
        c.axes[2] =  axis(SDL_GAMEPAD_AXIS_RIGHTX);
        c.axes[3] = -axis(SDL_GAMEPAD_AXIS_RIGHTY);

        Sint16 lt = SDL_GetGamepadAxis(gc, SDL_GAMEPAD_AXIS_LEFT_TRIGGER);
        Sint16 rt = SDL_GetGamepadAxis(gc, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);
        c.triggers[0] = lt / 32767.0f;
        c.triggers[1] = rt / 32767.0f;
    }

    SDL_Scancode SDLInputBackend::KeyToScancode(Key key)
    {
        switch (key)
        {
        case Key::A: return SDL_SCANCODE_A; case Key::B: return SDL_SCANCODE_B;
        case Key::C: return SDL_SCANCODE_C; case Key::D: return SDL_SCANCODE_D;
        case Key::E: return SDL_SCANCODE_E; case Key::F: return SDL_SCANCODE_F;
        case Key::G: return SDL_SCANCODE_G; case Key::H: return SDL_SCANCODE_H;
        case Key::I: return SDL_SCANCODE_I; case Key::J: return SDL_SCANCODE_J;
        case Key::K: return SDL_SCANCODE_K; case Key::L: return SDL_SCANCODE_L;
        case Key::M: return SDL_SCANCODE_M; case Key::N: return SDL_SCANCODE_N;
        case Key::O: return SDL_SCANCODE_O; case Key::P: return SDL_SCANCODE_P;
        case Key::Q: return SDL_SCANCODE_Q; case Key::R: return SDL_SCANCODE_R;
        case Key::S: return SDL_SCANCODE_S; case Key::T: return SDL_SCANCODE_T;
        case Key::U: return SDL_SCANCODE_U; case Key::V: return SDL_SCANCODE_V;
        case Key::W: return SDL_SCANCODE_W; case Key::X: return SDL_SCANCODE_X;
        case Key::Y: return SDL_SCANCODE_Y; case Key::Z: return SDL_SCANCODE_Z;
        case Key::Num0: return SDL_SCANCODE_0; case Key::Num1: return SDL_SCANCODE_1;
        case Key::Num2: return SDL_SCANCODE_2; case Key::Num3: return SDL_SCANCODE_3;
        case Key::Num4: return SDL_SCANCODE_4; case Key::Num5: return SDL_SCANCODE_5;
        case Key::Num6: return SDL_SCANCODE_6; case Key::Num7: return SDL_SCANCODE_7;
        case Key::Num8: return SDL_SCANCODE_8; case Key::Num9: return SDL_SCANCODE_9;
        case Key::Numpad0: return SDL_SCANCODE_KP_0; case Key::Numpad1: return SDL_SCANCODE_KP_1;
        case Key::Numpad2: return SDL_SCANCODE_KP_2; case Key::Numpad3: return SDL_SCANCODE_KP_3;
        case Key::Numpad4: return SDL_SCANCODE_KP_4; case Key::Numpad5: return SDL_SCANCODE_KP_5;
        case Key::Numpad6: return SDL_SCANCODE_KP_6; case Key::Numpad7: return SDL_SCANCODE_KP_7;
        case Key::Numpad8: return SDL_SCANCODE_KP_8; case Key::Numpad9: return SDL_SCANCODE_KP_9;
        case Key::NumpadAdd:      return SDL_SCANCODE_KP_PLUS;
        case Key::NumpadSubtract: return SDL_SCANCODE_KP_MINUS;
        case Key::NumpadMultiply: return SDL_SCANCODE_KP_MULTIPLY;
        case Key::NumpadDivide:   return SDL_SCANCODE_KP_DIVIDE;
        case Key::NumpadEnter:    return SDL_SCANCODE_KP_ENTER;
        case Key::NumpadDecimal:  return SDL_SCANCODE_KP_PERIOD;
        case Key::NumLock:        return SDL_SCANCODE_NUMLOCKCLEAR;
        case Key::F1:  return SDL_SCANCODE_F1;  case Key::F2:  return SDL_SCANCODE_F2;
        case Key::F3:  return SDL_SCANCODE_F3;  case Key::F4:  return SDL_SCANCODE_F4;
        case Key::F5:  return SDL_SCANCODE_F5;  case Key::F6:  return SDL_SCANCODE_F6;
        case Key::F7:  return SDL_SCANCODE_F7;  case Key::F8:  return SDL_SCANCODE_F8;
        case Key::F9:  return SDL_SCANCODE_F9;  case Key::F10: return SDL_SCANCODE_F10;
        case Key::F11: return SDL_SCANCODE_F11; case Key::F12: return SDL_SCANCODE_F12;
        case Key::LeftShift:  return SDL_SCANCODE_LSHIFT;
        case Key::RightShift: return SDL_SCANCODE_RSHIFT;
        case Key::LeftCtrl:   return SDL_SCANCODE_LCTRL;
        case Key::RightCtrl:  return SDL_SCANCODE_RCTRL;
        case Key::LeftAlt:    return SDL_SCANCODE_LALT;
        case Key::RightAlt:   return SDL_SCANCODE_RALT;
        case Key::LeftSuper:  return SDL_SCANCODE_LGUI;
        case Key::RightSuper: return SDL_SCANCODE_RGUI;
        case Key::Up:       return SDL_SCANCODE_UP;
        case Key::Down:     return SDL_SCANCODE_DOWN;
        case Key::Left:     return SDL_SCANCODE_LEFT;
        case Key::Right:    return SDL_SCANCODE_RIGHT;
        case Key::Home:     return SDL_SCANCODE_HOME;
        case Key::End:      return SDL_SCANCODE_END;
        case Key::PageUp:   return SDL_SCANCODE_PAGEUP;
        case Key::PageDown: return SDL_SCANCODE_PAGEDOWN;
        case Key::Insert:   return SDL_SCANCODE_INSERT;
        case Key::Delete:   return SDL_SCANCODE_DELETE;
        case Key::Enter:       return SDL_SCANCODE_RETURN;
        case Key::Backspace:   return SDL_SCANCODE_BACKSPACE;
        case Key::Tab:         return SDL_SCANCODE_TAB;
        case Key::Space:       return SDL_SCANCODE_SPACE;
        case Key::Escape:      return SDL_SCANCODE_ESCAPE;
        case Key::CapsLock:    return SDL_SCANCODE_CAPSLOCK;
        case Key::ScrollLock:  return SDL_SCANCODE_SCROLLLOCK;
        case Key::PrintScreen: return SDL_SCANCODE_PRINTSCREEN;
        case Key::Pause:       return SDL_SCANCODE_PAUSE;
        case Key::Comma:        return SDL_SCANCODE_COMMA;
        case Key::Period:       return SDL_SCANCODE_PERIOD;
        case Key::Slash:        return SDL_SCANCODE_SLASH;
        case Key::Backslash:    return SDL_SCANCODE_BACKSLASH;
        case Key::Semicolon:    return SDL_SCANCODE_SEMICOLON;
        case Key::Apostrophe:   return SDL_SCANCODE_APOSTROPHE;
        case Key::GraveAccent:  return SDL_SCANCODE_GRAVE;
        case Key::LeftBracket:  return SDL_SCANCODE_LEFTBRACKET;
        case Key::RightBracket: return SDL_SCANCODE_RIGHTBRACKET;
        case Key::Minus:        return SDL_SCANCODE_MINUS;
        case Key::Equal:        return SDL_SCANCODE_EQUALS;

        default: return SDL_SCANCODE_UNKNOWN;
        }
    }
}

#endif
