//
// Created by Plutex on 11/29/26.
//

#ifndef PLUENGINE_INPUTBACKENDFACTORY_H
#define PLUENGINE_INPUTBACKENDFACTORY_H

#include "PluSTL/PluSTL_FWD.h"
#include "PluEngine/Core.h"

namespace Plu
{
    class EngineObjectManager;
    class PlatformInputBackend;

    class PLUPLATFORM_API InputBackendFactory
    {
    public:
        // The object manager owns the backend.
        static TUsePointer<PlatformInputBackend> Create(const TUsePointer<EngineObjectManager>& objectManager);
    };
}

#endif //PLUENGINE_INPUTBACKENDFACTORY_H
