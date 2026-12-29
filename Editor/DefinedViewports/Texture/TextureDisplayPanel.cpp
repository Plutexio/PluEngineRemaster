//
// Created by Plutex on 1/14/26.
//

#include "TextureDisplayPanel.h"
#include "PluEngine/AssetCore/EngineAssetManager.h"

#include "PluEngine/Application.h"
#include "PluEngine/AssetTypes/Image/ImageInfo.h"
#include "PluEngine/Render/GraphicsAPIController.h"

extern Plu::ApplicationInfo* gApplicationInfo;

Plu::String Plu::TextureDisplayPanel::GetPanelName()
{
	return "Properties";
}

void Plu::TextureDisplayPanel::OnClosed()
{
}

void Plu::TextureDisplayPanel::OnOpened()
{
}

void Plu::TextureDisplayPanel::OnUpdate(float deltaTime)
{
	if (BeginPanel())
	{
		TUsePointer<ImageInfo> image = gApplicationInfo->AppAssetManager->GetAssetData(GetParentViewport()->GetAssetDescriptor());
		if (image) {
			ImGui::Text("%u x %u, %u channel(s)", image->GetWidth(), image->GetHeight(), image->GetChannels());
		    if (!gApplicationInfo->AppGraphicsApiController->IsTextureLoaded(image->Uuid)) {
		        gApplicationInfo->AppGraphicsApiController->LoadTexture(image);
		    }
		    UInt32 width = image->GetWidth();
		    UInt32 height = image->GetHeight();
		    ImTextureID id = gApplicationInfo->AppGraphicsApiController->GetImGuiTextureForTexture(image->Uuid, ColorChannel::RGB);
		    ImGui::Image(id, {static_cast<float>(width), static_cast<float>(height)});
		}
	}
	EndPanel();
}
