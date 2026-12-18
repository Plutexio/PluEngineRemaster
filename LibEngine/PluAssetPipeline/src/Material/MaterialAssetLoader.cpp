//
// Created by Plutex on 12/18/26.
//

#include "PluEngine/AssetPipeline/Material/MaterialAssetLoader.h"

#include "PluEngine/AssetTypes/Material/Material.h"
#include "PluEngine/AssetTypes/ShaderInfo/ShaderInfo.h"
#include "PluEngine/AssetCore/AssetDescriptor.h"
#include "PluEngine/AssetCore/EngineAssetManager.h"
#include "PluEngine/Core/DiskManager.h"
#include "PluEngine/Core/Reflection/ReflectionBase.h"
#include "PluEngine/Core/Reflection/TypeTraits.h"

// MOCKUP. Intended on-disk layout:
// {
//   "typeName": "MaterialInfo", "uuid": ..., <reflected MaterialInfo properties>,
//   "parameters": [ { "shaderParam": <reflected ShaderParameter>, "value": <primitive JSON> }, ... ]
// }
// "value" is written by the PrimitiveTypeInfo named in ShaderParameter::Type.
//
// TODO(material):
//  - array parameters (ShaderParameter::NumElements > 1): Data holds a single element for now
//  - ownership of MaterialParameter::Data (free it through PrimitiveTypeInfo::DestroyScratchPtr)
//  - MaterialParameter::PrimType is not filled in yet; save looks the type up by name instead
//  - reconcile the stored parameters with the shader's current parameter list (ShaderManager, PluRender)

Plu::String Plu::MaterialAssetLoader::GetSupportedAssetType()
{
    return MaterialInfo::GetStaticClass()->TypeName;
}

bool Plu::MaterialAssetLoader::LoadAssetData(TUsePointer<AssetDescriptor> assetDesc,
    TOwningPointer<IAssetData> *assetDataToPopulate, TUsePointer<EngineAssetManager> assetManager,
    TUsePointer<EngineObjectManager> objectManager, TUsePointer<SceneManager> sceneManager)
{
    PLU_PROFILE_SCOPE("MaterialAssetLoader::LoadAssetData");

    std::optional<JSON> jsonOpt = DiskManager::LoadJson(assetDesc->AssetPath.ToString().ToWide());
    if (!jsonOpt.has_value()) {
        PLU_CORE_ERROR("Failed to read Material JSON at {}", assetDesc->AssetPath.ToString().CStr());
        return false;
    }

    DeserializationContext dc;
    dc.assetManager  = assetManager;
    dc.scenesManager = sceneManager;

    auto* material = static_cast<MaterialInfo*>(MaterialInfo::GetStaticClass()->Construct());
    if (!material) return false;
    TypeSerializer<TypeInfo*>::Deserialize(&dc, jsonOpt.value(), MaterialInfo::GetStaticClass(), material);

    material->Parameters.Clear();
    if (jsonOpt->contains("parameters")) {
        for (const JSON& parameterJson : jsonOpt.value()["parameters"]) {
            if (!parameterJson.contains("shaderParam")) continue;

            MaterialParameter parameter;
            TypeSerializer<TypeInfo*>::Deserialize(&dc, parameterJson["shaderParam"],
                                                   ShaderParameter::GetStaticClass(), &parameter.ShaderParam);

            PrimitiveTypeInfo* primType = TypeRegistry::GetInstance()->FindPrimitiveByName(parameter.ShaderParam.Type);
            if (!primType) {
                PLU_CORE_WARN("Material load: parameter '{}' has unknown type '{}', skipping",
                              parameter.ShaderParam.Name.CStr(), parameter.ShaderParam.Type.CStr());
                continue;
            }
            if (parameter.ShaderParam.NumElements != 1) {
                PLU_CORE_WARN("Material load: array parameter '{}' is not supported yet, skipping",
                              parameter.ShaderParam.Name.CStr());
                continue;
            }

            parameter.Data = primType->ConstructScratchPtr();
            if (parameterJson.contains("value"))
                primType->DeserializePtr(&dc, parameterJson["value"], parameter.Data);

            material->Parameters.PushBack(parameter);
        }
    }

    *assetDataToPopulate = TOwningPointer(static_cast<IAssetData*>(material));
    return true;
}

#ifdef PLU_ENGINE_EDITOR_BUILD
Plu::TypeInfo * Plu::MaterialAssetLoader::GetAssetTypeViewportClass()
{
    // Editor-side class, resolved by name so LibEngine stays free of an Editor include.
    return TypeRegistry::GetInstance()->GetTypeOfName("MaterialInfoViewport");
}

bool Plu::MaterialAssetLoader::DispatchAssetSave(TUsePointer<AssetDescriptor> assetDesc,
    TUsePointer<EngineAssetManager> assetManager, TUsePointer<EngineObjectManager> objectManager,
    TUsePointer<SceneManager> sceneManager)
{
    PLU_PROFILE_SCOPE("MaterialAssetLoader::DispatchAssetSave");

    TUsePointer<IAssetData> data = assetManager->GetAssetData(assetDesc);
    auto* material = dynamic_cast<MaterialInfo*>(data.GetRaw());
    if (!material) {
        PLU_CORE_ERROR("Material save: asset data is not a MaterialInfo");
        return false;
    }

    JSON json = TypeSerializer<TypeInfo*>::Serialize(assetDesc->AssetType, material);

    json["parameters"] = JSON::array();
    for (MaterialParameter& parameter : material->Parameters) {
        PrimitiveTypeInfo* primType = TypeRegistry::GetInstance()->FindPrimitiveByName(parameter.ShaderParam.Type);
        if (!primType || !parameter.Data) {
            PLU_CORE_WARN("Material save: parameter '{}' has no type or value, skipping",
                          parameter.ShaderParam.Name.CStr());
            continue;
        }

        JSON parameterJson;
        parameterJson["shaderParam"] = TypeSerializer<TypeInfo*>::Serialize(ShaderParameter::GetStaticClass(),
                                                                            &parameter.ShaderParam);
        parameterJson["value"] = primType->SerializePtr(parameter.Data);
        json["parameters"].push_back(parameterJson);
    }

    json["uuid"] = material->Uuid.getUUID();
    DiskManager::SaveJson(assetDesc->AssetPath.ToString().ToWide(), json);
    return true;
}

bool Plu::MaterialAssetLoader::IsAssetCreatable()
{
    return true;
}

bool Plu::MaterialAssetLoader::CanImportAsset(Path assetPath, TUsePointer<EngineAssetManager> assetManager,
    TUsePointer<EngineObjectManager> objectManager)
{
    return false;
}
#endif
