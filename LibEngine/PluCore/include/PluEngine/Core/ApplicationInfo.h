//
// Created by Plutex on 12/30/25.
//

#ifndef PLUENGINE_APPLICATIONINFO_H
#define PLUENGINE_APPLICATIONINFO_H

#include "PluSTL/PluSTL_FWD.h"
#include "PluEngine/Core.h"

namespace Plu
{
    // Every major subsystem, in one bundle passed down to whatever needs a sibling. It lives in
    // PluCore rather than beside Application because half the engine takes an ApplicationInfo*
    // parameter, and a type from the top layer cannot be named by the layers below it.
    // Only forward declarations are needed here: the struct holds nothing but TUsePointers, so no
    // subsystem header comes with it. Application still owns the instance and fills it in.
    struct PLUCORE_API ApplicationInfo
    {
        TUsePointer<class IPlatform> AppPlatform;
        // Alias of window 0. WindowsManager owns the full list.
        TUsePointer<class IWindow> AppWindow;
        TUsePointer<class WindowsManager> AppWindowsManager;
        TUsePointer<class EngineObjectManager> AppObjectManager;
        TUsePointer<class SceneManager> AppScenesManager;
        TUsePointer<class EngineAssetManager> AppAssetManager;
        TUsePointer<class InputManager> AppInputManager;
        TUsePointer<class IPythonManager> AppPythonManager;
        TUsePointer<class ThreadPool> AppThreadPool;
        TUsePointer<class GraphicsApiController> AppGraphicsApiController;
        TUsePointer<class ShaderManager> AppShaderManager;
        TUsePointer<class ImGuiManager> AppImGuiManager;
        TUsePointer<class PlatformInputBackend> AppInputBackend;

        TUsePointer<class GameClient> Client;

        [[nodiscard]] class DeserializationContext* ConstructDeserializationContext() const;
    };
}

#endif //PLUENGINE_APPLICATIONINFO_H
