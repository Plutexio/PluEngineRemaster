//
// Created by Plutex on 12/19/26.
//

#include <PluEngine/AssetTypes/Material/Material.h>

static bool IsSameParameter(const Plu::ShaderParameter& a, const Plu::ShaderParameter& b)
{
    return a.Name == b.Name && a.Type == b.Type && a.NumElements == b.NumElements;
}

void Plu::MaterialInfo::SyncParameters(const DynamicArray<ShaderParameter>& shaderParams)
{
    DynamicArray<MaterialParameter> parametersToDestroy;
    for (const auto &matParam : Parameters) {
        bool paramOk = false;
        for (const auto &shaderParam: shaderParams) {
             if (IsSameParameter(matParam.ShaderParam, shaderParam)) {
                    paramOk = true;
                    break;
             }
        }
        if (!paramOk) {
             parametersToDestroy.PushBack(matParam);
        }
    }
    for (const auto &paramToDestroy: parametersToDestroy) {
        if (paramToDestroy.PrimType && paramToDestroy.Data) {
            paramToDestroy.PrimType->DestroyScratchArrayPtr(paramToDestroy.Data);
        }
        Parameters.RemoveIf([&paramToDestroy](const MaterialParameter &param) -> bool {
             return IsSameParameter(param.ShaderParam, paramToDestroy.ShaderParam);
        });
    }

    for (const auto& shaderParam : shaderParams) {
        MaterialParameter* existing = nullptr;
        for (MaterialParameter& param : Parameters) {
            if (IsSameParameter(param.ShaderParam, shaderParam)) {
                existing = &param;
                break;
            }
        }
        if (existing) {
            existing->ShaderParam = shaderParam;
            continue;
        }

        PrimitiveTypeInfo* primType;
        if (shaderParam.IsTextureParam()) {
            primType = TypeRegistry::GetInstance()->FindPrimitiveByT<UInt64>();
        } else {
            primType = TypeRegistry::GetInstance()->FindPrimitiveByName(shaderParam.Type);
        }
        if (!primType) {
            PLU_CORE_WARN("Material sync: shader parameter '{}' has unknown type '{}', skipping",
                          shaderParam.Name.CStr(), shaderParam.Type.CStr());
            continue;
        }

        MaterialParameter materialParam{};
        materialParam.ShaderParam = shaderParam;
        materialParam.PrimType = primType;
        materialParam.Data = primType->ConstructScratchArrayPtr(std::max(shaderParam.NumElements, 1));
        Parameters.PushBack(materialParam);
    }
}
