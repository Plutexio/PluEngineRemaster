//
// Created by Plutex on 25.01.2026.
//

#ifndef PLUENGINE_MATERIAL_H
#define PLUENGINE_MATERIAL_H

#include "PluEngine/Core.h"
#include "PluEngine/Core/IAssetData.h"
#include "Material.generated.h"

namespace Plu
{
    struct ShaderInfo;
    PLU_STRUCT(PyExport)
    struct PLUASSETTYPES_API MaterialInfo : IAssetData
    {
        REFLECTION_BODY_MATERIALINFO()

        PLU_PROPERTY()
        TUsePointer<ShaderInfo> MaterialShader;
    };
}

#endif //PLUENGINE_MATERIAL_H
