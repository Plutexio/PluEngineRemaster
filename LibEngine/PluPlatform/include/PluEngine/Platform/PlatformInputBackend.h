//
// Created by Plutex on 11/29/26.
//

#ifndef PLUENGINE_PLATFORMINPUTBACKEND_H
#define PLUENGINE_PLATFORMINPUTBACKEND_H

#include "PluSTL/PluSTL_FWD.h"
#include "PluEngine/Core.h"
#include "PluEngine/Core/InputInfo.h"
#include "PluEngine/Core/Objects/EngineObject.h"
#include "PlatformInputBackend.generated.h"

namespace Plu
{
    class IWindow;

    inline constexpr int kMaxControllers = 4;

    // Only collects the state of the devices. Delivering it to the game is InputManager's job.
    PLU_CLASS(Abstract)
    class PLUPLATFORM_API PlatformInputBackend : public EngineObject
    {
        REFLECTION_BODY_PLATFORMINPUTBACKEND()
    private:
        TUsePointer<IWindow> mWindow;

        bool mMousePositionStale = true;
        bool mMouseCaptured = false;
        bool mMouseCentered = false;

        void ReleaseAll();
    protected:
        KeyboardState mKeyboard{};
        MouseState mMouse{};
        GenericController mControllers[kMaxControllers]{};

        [[nodiscard]] TUsePointer<IWindow> GetWindow() const;

        // Reads the devices into mKeyboard, mMouse and mControllers.
        virtual void PollDevices() = 0;
        virtual void ApplyRumble(int index, float low, float high) = 0;
        virtual void ApplyMouseCapture(bool captured) = 0;
    public:
        explicit PlatformInputBackend() = default;
        ~PlatformInputBackend() override = default;

        virtual bool Init() = 0;
        // Must run before the platform shuts down.
        virtual void Shutdown() = 0;

        // Call every frame, focused or not: losing focus releases everything that was held.
        void Update(bool hasFocus);
        // Resets the per-frame deltas (scroll).
        void EndFrame();

        [[nodiscard]] const KeyboardState& GetKeyboard() const;
        [[nodiscard]] const MouseState& GetMouse() const;
        [[nodiscard]] const GenericController& GetController(int index) const;
        // Null when no controller is connected.
        [[nodiscard]] const GenericController* GetFirstConnected() const;

        // Motor strengths in [0, 1].
        void SetRumble(int index, float low, float high);

        void SetMouseCaptured(bool captured);
        [[nodiscard]] bool IsMouseCaptured() const;

        void SetMouseCentered(bool centered);
        [[nodiscard]] bool IsMouseCentered() const;

        // Makes the next delta count from the cursor's current position. Call after warping it.
        virtual void ResyncMousePosition() = 0;

        // The window mouse positions are relative to.
        void SetWindow(const TUsePointer<IWindow>& window);

        // Advances a button by one frame.
        static void TickState(ButtonState& state, bool isPhysicallyDown);
    };
}

#endif //PLUENGINE_PLATFORMINPUTBACKEND_H
