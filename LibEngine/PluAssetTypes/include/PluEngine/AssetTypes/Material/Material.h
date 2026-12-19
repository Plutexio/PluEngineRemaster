//
// Created by Plutex on 25.01.2026.
//

#ifndef PLUENGINE_MATERIAL_H
#define PLUENGINE_MATERIAL_H

#include "PluEngine/Core.h"
#include "PluEngine/Core/IAssetData.h"
#include "Material.generated.h"
#include "PluEngine/AssetTypes/ShaderInfo/ShaderInfo.h"

namespace Plu
{
    struct ShaderInfo;

    PLU_STRUCT()
    struct PLUASSETTYPES_API MaterialParameter
    {
        REFLECTION_BODY_MATERIALPARAMETER()

        PLU_PROPERTY()
        ShaderParameter ShaderParam;

        PLU_PROPERTY()
        PrimitiveTypeInfo* PrimType = nullptr;

        PLU_PROPERTY()
        void* Data = nullptr;
    };

    PLU_STRUCT(PyExport)
    struct PLUASSETTYPES_API MaterialInfo : IAssetData
    {
        REFLECTION_BODY_MATERIALINFO()

        PLU_PROPERTY()
        TUsePointer<ShaderInfo> MaterialShader;

        PLU_PROPERTY()
        DynamicArray<MaterialParameter> Parameters;

        void SyncParameters(const DynamicArray<ShaderParameter>& shaderParams);
    };
}

#endif //PLUENGINE_MATERIAL_H
