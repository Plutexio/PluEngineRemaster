//
// Created by Plutex on 11/29/26.
//

#include "PluEngine/Platform/PlatformInputBackend.h"

#include <algorithm>

#include "PluEngine/Platform/Window.h"

namespace Plu
{
    void PlatformInputBackend::SetWindow(const TUsePointer<IWindow>& window)
    {
        mWindow = window;
        // The position is relative to the window, so the old one means nothing now.
        mMousePositionStale = true;
    }

    TUsePointer<IWindow> PlatformInputBackend::GetWindow() const
    {
        return mWindow;
    }

    void PlatformInputBackend::Update(bool hasFocus)
    {
        if (hasFocus)
        {
            if (mMousePositionStale)
            {
                ResyncMousePosition();
                mMousePositionStale = false;
            }
            PollDevices();
        }
        else
        {
            ReleaseAll();
            mMousePositionStale = true;
        }
    }

    void PlatformInputBackend::EndFrame()
    {
        mMouse.scrollX = 0.0f;
        mMouse.scrollY = 0.0f;
    }

    void PlatformInputBackend::ReleaseAll()
    {
        for (ButtonState& state : mKeyboard.keys)
            TickState(state, false);
        for (ButtonState& state : mMouse.buttons)
            TickState(state, false);
        mMouse.deltaX = mMouse.deltaY = 0.0f;
        mMouse.scrollX = mMouse.scrollY = 0.0f;

        for (GenericController& controller : mControllers)
        {
            for (ButtonState& state : controller.buttons)
                TickState(state, false);
            for (float& axis : controller.axes)
                axis = 0.0f;
            for (float& trigger : controller.triggers)
                trigger = 0.0f;
        }
    }

    const KeyboardState& PlatformInputBackend::GetKeyboard() const
    {
        return mKeyboard;
    }

    const MouseState& PlatformInputBackend::GetMouse() const
    {
        return mMouse;
    }

    const GenericController& PlatformInputBackend::GetController(int index) const
    {
        return mControllers[index >= 0 && index < kMaxControllers ? index : 0];
    }

    const GenericController* PlatformInputBackend::GetFirstConnected() const
    {
        for (const GenericController& controller : mControllers)
            if (controller.connected)
                return &controller;
        return nullptr;
    }

    void PlatformInputBackend::SetRumble(int index, float low, float high)
    {
        if (index < 0 || index >= kMaxControllers || !mControllers[index].connected) return;

        mControllers[index].rumbleLow  = std::clamp(low, 0.0f, 1.0f);
        mControllers[index].rumbleHigh = std::clamp(high, 0.0f, 1.0f);
        ApplyRumble(index, mControllers[index].rumbleLow, mControllers[index].rumbleHigh);
    }

    void PlatformInputBackend::SetMouseCaptured(bool captured)
    {
        if (captured == mMouseCaptured) return;
        mMouseCaptured = captured;
        ApplyMouseCapture(captured);
    }

    bool PlatformInputBackend::IsMouseCaptured() const
    {
        return mMouseCaptured;
    }

    void PlatformInputBackend::SetMouseCentered(bool centered)
    {
        mMouseCentered = centered;
        mMousePositionStale = true;
    }

    bool PlatformInputBackend::IsMouseCentered() const
    {
        return mMouseCentered;
    }

    void PlatformInputBackend::TickState(ButtonState& state, bool isPhysicallyDown)
    {
        switch (state)
        {
            case ButtonState::Released:
                if (isPhysicallyDown) state = ButtonState::Pressed;
                break;
            case ButtonState::Pressed:
                state = isPhysicallyDown ? ButtonState::Held : ButtonState::JustReleased;
                break;
            case ButtonState::Held:
                if (!isPhysicallyDown) state = ButtonState::JustReleased;
                break;
            case ButtonState::JustReleased:
                state = isPhysicallyDown ? ButtonState::Pressed : ButtonState::Released;
                break;
        }
    }
}
