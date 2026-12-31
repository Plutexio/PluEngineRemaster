//
// Created by Plutex on 12/4/26.
//

#ifndef PLUENGINE_RENDERSTRUCTS_H
#define PLUENGINE_RENDERSTRUCTS_H

#include "PluBase/PluUUID.h"
#include "PluBase/Types.h"
#include "PluEngine/Core.h"
#include "PluEngine/Gameplay/Components/CameraComponent.h"
#include "PluEngine/Gameplay/Debug/DebugDrawAdapter.h"
#include "RenderStructs.generated.h"

namespace Plu
{
    struct CameraView;
    using GPUMeshHandle = PluUUIDType;

    PLU_STRUCT()
    struct PLURENDER_API RenderItem
    {
        REFLECTION_BODY_RENDERITEM()

        PluUUID Material;
        GPUMeshHandle Mesh;
        UInt32 FirstInstance;
        UInt32 InstanceCount;
    };

    PLU_STRUCT()
    struct PLURENDER_API RenderView
    {
        REFLECTION_BODY_RENDERVIEW()

        PluUUIDType TargetID;
        CameraView View;

        VisualizeMode Visualize;

        Bool DirLightPresent = false;
        Vec3 DirLightDirection;
        Vec3 DirLightColor;
        Matrix4 DirLightMatrix;
        PluUUIDType DirLightTargetID;

        DynamicArray<Matrix4> Instances;
        DynamicArray<RenderItem> OpaqueItems;
    };
}

#endif //PLUENGINE_RENDERSTRUCTS_H
