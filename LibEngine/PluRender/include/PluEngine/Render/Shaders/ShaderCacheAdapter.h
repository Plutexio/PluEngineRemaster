//
// Created by Plutex on 11/29/26.
//

#ifndef PLUENGINE_SHADERCACHEADAPTER_H
#define PLUENGINE_SHADERCACHEADAPTER_H

#include "PluEngine/Core.h"

namespace Plu
{
    class PLURENDER_API ShaderCacheAdapter
    {
        MoveOnlyFunction<Path()> mHandler;
    public:
        ShaderCacheAdapter() = default;
        ~ShaderCacheAdapter() = default;

        static ShaderCacheAdapter* GetInstance();

        Path RequestPathForCache();
        void BindRequestHandler(MoveOnlyFunction<Path()> handler);
    };
}

#endif //PLUENGINE_SHADERCACHEADAPTER_H
