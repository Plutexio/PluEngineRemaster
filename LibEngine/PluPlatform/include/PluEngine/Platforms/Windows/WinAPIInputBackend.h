//
// Created by Plutex on 6.06.2026.
//

#ifndef PLUENGINE_WINAPIINPUTBACKEND_H
#define PLUENGINE_WINAPIINPUTBACKEND_H

#include "PluEngine/Core.h"

#ifdef PLU_PLATFORM_WINDOWS
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "PluEngine/Platform/PlatformInputBackend.h"
#include "WinAPIInputBackend.generated.h"

namespace Plu
{
    PLU_CLASS()
    class PLUPLATFORM_API WinAPIInputBackend final : public PlatformInputBackend
    {
        REFLECTION_BODY_WINAPIINPUTBACKEND()
    private:
        // XInputGetState is slow on empty slots, so those are probed only once in a while.
        ULONGLONG mNextControllerProbe[kMaxControllers]{};
        POINT mCaptureAnchor{};

        [[nodiscard]] HWND GetNativeWindow() const;
        void UpdateXInputController(DWORD index);

        static int KeyToVirtualKey(Key key);
    protected:
        void PollDevices() override;
        void ApplyRumble(int index, float low, float high) override;
        void ApplyMouseCapture(bool captured) override;
    public:
        explicit WinAPIInputBackend() = default;
        ~WinAPIInputBackend() override = default;

        bool Init() override;
        void Shutdown() override;

        void FeedMessage(UINT msg, WPARAM wParam, LPARAM lParam);

        void ResyncMousePosition() override;
    };
}

#endif

#endif //PLUENGINE_WINAPIINPUTBACKEND_H
