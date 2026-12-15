//
// Created by Plutex on 1/14/26.
//

#include "MaterialDetailsPanel.h"
#include "PluEngine/AssetCore/EngineAssetManager.h"

#include "EditorAppContext.h"
#include "PluEngine/Application.h"
#include "PluEngine/Core/Reflection/TypeTraits.h"
#include "PluEngine/AssetTypes/Material/Material.h"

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

void Plu::MaterialDetailsPanel::OnUpdate(float deltaTime)
{
	if (BeginPanel())
	{
		TUsePointer<MaterialInfo> material = gApplicationInfo->AppAssetManager->GetAssetData(GetParentViewport()->GetAssetDescriptor());
		if (material)
		{
			if (TypeSerializer<TypeInfo*>::EditorControl(MaterialInfo::GetStaticClass(), material.GetRaw())) {
				PanelChangedAsset();
			}
		}
	}
	EndPanel();
}
