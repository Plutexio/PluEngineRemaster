//
// Created by Plutex on 12/4/26.
//

#ifndef PLUENGINE_RENDERSTRUCTS_H
#define PLUENGINE_RENDERSTRUCTS_H

#include "PluBase/PluUUID.h"
#include "PluBase/Types.h"
#include "PluEngine/Core.h"
#include "RenderStructs.generated.h"

namespace Plu
{
    class RenderTarget;
    using GPUMeshHandle = PluUUIDType;

    PLU_STRUCT()
    struct PLURENDER_API RenderItem
    {
        REFLECTION_BODY_RENDERITEM()

        GPUMeshHandle Mesh;
        UInt32 FirstInstance;
        UInt32 InstanceCount;
    };

    PLU_STRUCT()
    struct PLURENDER_API RenderView
    {
        REFLECTION_BODY_RENDERVIEW()

        TUsePointer<RenderTarget> Target;
        Matrix4 View;
        Matrix4 Projection;

        DynamicArray<Matrix4> Instances;
        DynamicArray<RenderItem> OpaqueItems;
    };
}

#endif //PLUENGINE_RENDERSTRUCTS_H
