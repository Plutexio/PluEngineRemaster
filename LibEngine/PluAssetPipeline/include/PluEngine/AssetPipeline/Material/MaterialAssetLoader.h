//
// Created by Plutex on 12/18/26.
//

#ifndef PLUENGINE_MATERIALASSETLOADER_H
#define PLUENGINE_MATERIALASSETLOADER_H
#include "PluEngine/Core.h"
#include "PluEngine/AssetCore/AssetLoader.h"
#include "MaterialAssetLoader.generated.h"

namespace Plu
{
    // Loader for Material JSON assets (typeName "MaterialInfo").
    // MOCKUP: the material itself (shader reference) goes through reflection; the parameter
    // values (MaterialParameter::Data, type-erased) are written and read by hand, because the
    // generic serializer cannot handle a void* buffer.
    PLU_CLASS()
    class PLUASSETPIPELINE_API MaterialAssetLoader : public IAssetLoader
    {
        REFLECTION_BODY_MATERIALASSETLOADER()
    public:
        MaterialAssetLoader() = default;
        virtual ~MaterialAssetLoader() override = default;

        String GetSupportedAssetType() override;
        bool LoadAssetData(TUsePointer<AssetDescriptor> assetDesc, TOwningPointer<IAssetData> *assetDataToPopulate,
                           TUsePointer<EngineAssetManager> assetManager, TUsePointer<EngineObjectManager> objectManager,
                           TUsePointer<SceneManager> sceneManager) override;

#ifdef PLU_ENGINE_EDITOR_BUILD
        TypeInfo *GetAssetTypeViewportClass() override;
        bool DispatchAssetSave(TUsePointer<AssetDescriptor> assetDesc, TUsePointer<EngineAssetManager> assetManager,
                               TUsePointer<EngineObjectManager> objectManager, TUsePointer<SceneManager> sceneManager) override;
        bool IsAssetCreatable() override;
        bool CanImportAsset(Path assetPath, TUsePointer<EngineAssetManager> assetManager, TUsePointer<EngineObjectManager> objectManager) override;
#endif
    };
}

#endif //PLUENGINE_MATERIALASSETLOADER_H
