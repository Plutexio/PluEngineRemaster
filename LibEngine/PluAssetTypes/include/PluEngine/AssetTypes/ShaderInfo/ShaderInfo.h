//
// Created by Plutex on 12/14/26.
//

#ifndef PLUENGINE_SHADERINFO_H
#define PLUENGINE_SHADERINFO_H

#include "PluEngine/Core/IAssetData.h"
#include "PluEngine/EngineShaderParameters.h"
#include "ShaderInfo.generated.h"

namespace Plu
{
    PLU_STRUCT()
    struct PLUASSETTYPES_API ShaderParameter
    {
        REFLECTION_BODY_SHADERPARAMETER()

        PLU_PROPERTY()
        String Name = "";

        PLU_PROPERTY()
        String Type = "";

        PLU_PROPERTY()
        int NumElements = 1;

        PLU_PROPERTY()
        int Offset = 1;

        PLU_PROPERTY()
        UInt64 Size = 1;

        [[nodiscard]] bool IsTextureParam() const { return Type == "Texture";}
        [[nodiscard]] bool IsEngineParameter() const {return kEngineShaderParameters.Contains({Type, Name});}
    };

    PLU_STRUCT()
    struct PLUASSETTYPES_API ShaderInfo : public IAssetData
    {
        REFLECTION_BODY_SHADERINFO()

        DynamicArray<ShaderParameter> Parameters;
        UInt64 ParametersBufferSize = 0;
        bool ParametersLoaded = false;

        PLU_PROPERTY()
        Path RelativePathToSlang;
    };
}

#endif //PLUENGINE_SHADERINFO_H
