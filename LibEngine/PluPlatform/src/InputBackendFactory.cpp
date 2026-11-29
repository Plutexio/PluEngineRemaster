//
// Created by Plutex on 11/29/26.
//

#include "PluEngine/Platform/InputBackendFactory.h"

#include "PluEngine/Platform/PlatformInputBackend.h"
#ifdef PLU_PLATFORM_WINDOWS
#include "PluEngine/Platforms/Windows/WinAPIInputBackend.h"
#elif defined(PLU_PLATFORM_LINUX)
#include "PluEngine/Platforms/Linux/SDLInputBackend.h"
#endif
#include "PluEngine/Core/Objects/EngineObjectManager.h"

namespace Plu
{
    TUsePointer<PlatformInputBackend> InputBackendFactory::Create(const TUsePointer<EngineObjectManager>& objectManager)
    {
#ifdef PLU_PLATFORM_LINUX
        return objectManager->CreateObject(SDLInputBackend::GetStaticClass());
#elif defined(PLU_PLATFORM_WINDOWS)
        return objectManager->CreateObject(WinAPIInputBackend::GetStaticClass());
#else
        return nullptr;
#endif
    }
}
