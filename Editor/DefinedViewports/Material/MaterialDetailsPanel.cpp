//
// Created by Plutex on 1/14/26.
//

#include "MaterialDetailsPanel.h"
#include "PluEngine/AssetCore/EngineAssetManager.h"

#include "EditorAppContext.h"
#include "PluEngine/Application.h"
#include "PluEngine/AssetTypes/Image/ImageInfo.h"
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
		    ImGui::SeparatorText("Parameters");
		    for (const auto& param : material->Parameters) {
		        if (param.ShaderParam.IsEngineParameter()) continue;
		        if (param.ShaderParam.IsTextureParam()) {
		            UInt64* ptr = static_cast<UInt64 *>(param.Data);
		            TUsePointer<IAssetData> data = gApplicationInfo->AppAssetManager->GetAssetData(*ptr);
		            TUsePointer<ImageInfo> imageInfo = data.IsValid() ? data : nullptr;
		            if (TypeSerializer<TUsePointer<ImageInfo>>::EditorControl(&imageInfo, param.ShaderParam.Name)) {
		                PanelChangedAsset();
		            }
		            *ptr = imageInfo.IsValid() ? imageInfo->Uuid.getUUID() : 0;
		            continue;
		        }
		        if (param.ShaderParam.NumElements == 1) {
		            if (param.PrimType->EditorControlPtr(param.Data, param.ShaderParam.Name)) {
		                PanelChangedAsset();
		            }
		        } else {
		            if (param.ShaderParam.Name.ToLower().Contains("color")) {
		                if (param.ShaderParam.NumElements == 3) {
		                    if (ImGui::ColorEdit3(param.ShaderParam.Name.CStr(), static_cast<float *>(param.Data))) {
		                        PanelChangedAsset();
		                    }
		                } else if (param.ShaderParam.NumElements == 4) {
		                    if (ImGui::ColorEdit4(param.ShaderParam.Name.CStr(), static_cast<float *>(param.Data))) {
		                        PanelChangedAsset();
		                    }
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
	}
	EndPanel();
}
