//
// Created by Plutex on 12/4/26.
//

#ifndef PLUENGINE_RENDERTARGET_H
#define PLUENGINE_RENDERTARGET_H

#include "PluEngine/Core/Objects/EngineObject.h"
#include "RenderTarget.generated.h"

namespace Plu
{
    PLU_ENUM(PyNamespace=Plu)
    enum class RenderTargetType
    {
        COLOR1,
        COLOR3,
        DEPTH
    };

    PLU_STRUCT()
    struct PLURENDER_API RenderTargetInfo
    {
        REFLECTION_BODY_RENDERTARGETINFO()

        RenderTargetType Type;
        int Width;
        int Height;
    };

    PLU_CLASS()
    class PLURENDER_API RenderTarget : public EngineObject
    {
        REFLECTION_BODY_RENDERTARGET()
    public:
        RenderTarget();
        ~RenderTarget();
    };
}

#endif //PLUENGINE_RENDERTARGET_H
