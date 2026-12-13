//
// Created by Plutex on 11/29/26.
//

#ifndef PLUENGINE_SDLINPUTBACKEND_H
#define PLUENGINE_SDLINPUTBACKEND_H

#include "PluEngine/Core.h"

#ifdef PLU_PLATFORM_LINUX

#include "PluEngine/Platform/PlatformInputBackend.h"
#include "PluBase/Types.h"
#include <SDL3/SDL.h>
#include "SDLInputBackend.generated.h"

namespace Plu
{
    PLU_CLASS()
    class SDLInputBackend final : public PlatformInputBackend
    {
        REFLECTION_BODY_SDLINPUTBACKEND()
    private:
        SDL_Gamepad* mSDLControllers[kMaxControllers]{};

        SDL_WindowID mCapturedWindowID = 0;
        Vec2 mCaptureAnchor{0.0f};

        [[nodiscard]] SDL_Window* GetRelativeModeWindow() const;

        void OpenController(SDL_JoystickID instanceId);
        void CloseController(int slot);
        int InstanceIDToSlot(SDL_JoystickID id) const;
        void UpdateController(int slot);

        static SDL_Scancode KeyToScancode(Key key);
    protected:
        void PollDevices() override;
        void ApplyRumble(int index, float low, float high) override;
        void ApplyMouseCapture(bool captured) override;
    public:
        explicit SDLInputBackend() = default;
        ~SDLInputBackend() override = default;

        bool Init() override;
        void Shutdown() override;

        void FeedEvent(const SDL_Event& e);

        void ResyncMousePosition() override;
    };
}

#endif

#endif //PLUENGINE_SDLINPUTBACKEND_H
