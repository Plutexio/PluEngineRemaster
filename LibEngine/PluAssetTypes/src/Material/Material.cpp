//
// Created by Plutex on 12/19/26.
//

#include <PluEngine/AssetTypes/Material/Material.h>

void Plu::MaterialInfo::SyncParameters(const DynamicArray<ShaderParameter>& shaderParams)
{
       DynamicArray<MaterialParameter> parametersToDestroy;
       for (const auto& matParam : Parameters) {
              bool paramOk = false;
              for (const auto& shaderParam : shaderParams) {
                     if (matParam.ShaderParam.Name == shaderParam.Name &&
                         matParam.ShaderParam.Type == shaderParam.Type) {
                            paramOk = true;
                            break;
                     }
              }
              if (!paramOk) {
                     parametersToDestroy.PushBack(matParam);
              }
       }
       for (const auto& paramToDestroy : parametersToDestroy) {
              paramToDestroy.PrimType->DestroyScratchPtr(paramToDestroy.Data);
              Parameters.RemoveIf([paramToDestroy](const MaterialParameter& param) -> bool {
                     return param.ShaderParam.Name == paramToDestroy.ShaderParam.Name &&
                            param.ShaderParam.Type == paramToDestroy.ShaderParam.Type;
              });
       }
}
