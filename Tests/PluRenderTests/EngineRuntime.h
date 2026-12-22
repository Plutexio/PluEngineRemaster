#ifndef PLUENGINE_TESTS_ENGINERUNTIME_H
#define PLUENGINE_TESTS_ENGINERUNTIME_H

#include "PluBase/Log.h"
#include "PluBase/ThreadAffinity.h"

namespace PluTest
{
    struct EngineRuntime
    {
        EngineRuntime()
        {
            static const bool initialized = [] {
                Plu::Log::Init();
                Plu::RegisterMainThread();
                return true;
            }();
            (void)initialized;
        }
    };
}

#endif //PLUENGINE_TESTS_ENGINERUNTIME_H
