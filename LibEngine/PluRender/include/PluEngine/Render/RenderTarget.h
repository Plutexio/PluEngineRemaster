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
        COLOR1, //Color 1 (R)
        COLOR3, //Color 3 (R,G,B)
        COLOR3D, //Color 3 + Depth
        DEPTH // <-- This is depth :)
    };

    // Which color channels a preview of a render target shows; a single channel is shown as grayscale.
    PLU_ENUM(PyNamespace=Plu)
    enum class RenderTargetChannel
    {
        RGB,
        R,
        G,
        B
    };

    PLU_STRUCT()
    struct PLURENDER_API RenderTargetInfo
    {
        REFLECTION_BODY_RENDERTARGETINFO()

        RenderTargetType Type;
        int Width;
        int Height;
        String Name; // Shown in the editor (Render / GPU, Texture Viewer)
    };
}

#endif //PLUENGINE_RENDERTARGET_H
