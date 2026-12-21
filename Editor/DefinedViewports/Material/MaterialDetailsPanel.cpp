//
// Created by Plutex on 1/14/26.
//

#include "MaterialDetailsPanel.h"
#include "PluEngine/AssetCore/EngineAssetManager.h"

#include "EditorAppContext.h"
#include "PluEngine/Application.h"
#include "PluEngine/AssetTypes/Material/Material.h"
#include "PluEngine/Core/Reflection/TypeTraits.h"
#include "PluEngine/Render/Shaders/ShaderManager.h"

extern Plu::ApplicationInfo* gApplicationInfo;
extern Plu::EditorAppContext* gEditorAppContext;

Plu::String Plu::MaterialDetailsPanel::GetPanelName()
{
	return "Properties";
}

void Plu::MaterialDetailsPanel::OnClosed()
{
}

void Plu::MaterialDetailsPanel::OnOpened()
{
}

const Plu::StaticArray<Plu::String, 4> ComponentsSigns = {
    "X",
    "Y",
    "Z",
    "W"
};

void Plu::MaterialDetailsPanel::OnUpdate(float deltaTime)
{
	if (BeginPanel())
	{
		TUsePointer<MaterialInfo> material = gApplicationInfo->AppAssetManager->GetAssetData(GetParentViewport()->GetAssetDescriptor());
		if (material)
		{
		    gApplicationInfo->AppShaderManager->ResolveMaterial(material);
			if (TypeSerializer<TUsePointer<ShaderInfo>>::EditorControl(&material->MaterialShader, "Material's Shader")) {
				PanelChangedAsset();
			}
		    for (const auto& param : material->Parameters) {
		        if (param.ShaderParam.NumElements == 1) {
		            if (param.PrimType->EditorControlPtr(param.Data, param.ShaderParam.Name)) {
		                PanelChangedAsset();
		            }
		        } else {
		            char* paramData = static_cast<char *>(param.Data);
		            for (int i = 0; i < param.ShaderParam.NumElements; i++) {
		                char* itemData = paramData + i * param.PrimType->TypeSize;
		                if (param.PrimType->EditorControlPtr(itemData, String::Format("{0} {1}", param.ShaderParam.Name, ComponentsSigns[i]))) {
		                    PanelChangedAsset();
		                }
		            }
		        }
		    }
		}
	}
	EndPanel();
}
