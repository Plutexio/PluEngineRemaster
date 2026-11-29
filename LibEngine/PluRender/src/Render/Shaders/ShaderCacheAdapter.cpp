//
// Created by Plutex on 11/29/26.
//

#include "PluEngine/Render/Shaders/ShaderCacheAdapter.h"

static Plu::ShaderCacheAdapter* gShaderCacheAdapter = nullptr;

Plu::ShaderCacheAdapter * Plu::ShaderCacheAdapter::GetInstance()
{
    if (!gShaderCacheAdapter) gShaderCacheAdapter = new ShaderCacheAdapter();
    return gShaderCacheAdapter;
}

Plu::Path Plu::ShaderCacheAdapter::RequestPathForCache()
{
    return mHandler();
}

void Plu::ShaderCacheAdapter::BindRequestHandler(MoveOnlyFunction<Path()> handler)
{
    mHandler = std::move(handler);
}
