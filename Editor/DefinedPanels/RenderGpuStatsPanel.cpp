//
// Created by Plutex on 2026-06-26.
//

#include "RenderGpuStatsPanel.h"
#include "PluEngine/FrameDemand.h"

#include <algorithm>
#include <iterator>

#include "Panels/EditorPanelManager.h"
#include "PluEngine/Application.h"
#include "PluEngine/AssetCore/AssetDescriptor.h"
#include "PluEngine/AssetCore/EngineAssetManager.h"
#include "PluEngine/PluUtils.h"
#include "PluEngine/Render/GraphicsAPIController.h"
#include "TextureViewerPanel.h"
#include "UI/IconsFontAwesome7.h"
#include "imgui.h"

Plu::String Plu::RenderGpuStatsPanel::GetPanelName()
{
	return ICON_FA_DISPLAY " Render / GPU";
}

void Plu::RenderGpuStatsPanel::OnUpdate(float deltaTime)
{
	if (BeginPanel()) {
		DrawVulkanValidationSection();
	    DrawRenderTargetsSection();
	}
	EndPanel();
}

void Plu::RenderGpuStatsPanel::DrawVulkanValidationSection()
{
	ImGui::SeparatorText("Vulkan Validation");
	ImGui::TextDisabled("Saved to VulkanValidationSettings.json, applied on the next start.");

	TypeInfo* settingsType = VulkanValidationSettings::GetStaticClass();
	for (auto prop : settingsType->Properties) {
		if (prop->EditorControl(&mValidationSettings, MakeStringForDisplay(prop->PropertyName), settingsType)) {
			if (!mValidationSettings.Save()) {
				PLU_CORE_ERROR("Failed to save VulkanValidationSettings.json");
			}
		}
	}
}
void Plu::RenderGpuStatsPanel::DrawRenderTargetsSection()
{
    ImGui::SeparatorText("Render Targets");
    DynamicArray<RenderTargetUIInfo> targets = mApplicationInfo->AppGraphicsApiController->GetRenderTargetsInfo();
    for (const auto& info : targets) {
        ImGui::Text("UUID %s - Depth %s, Color %s", info.UUID.toString().CStr(), info.HasDepth ? "Yes" : "No", info.HasColor ? "Yes" : "No");
    }
}

void Plu::RenderGpuStatsPanel::OnHide()
{
}

void Plu::RenderGpuStatsPanel::OnShow()
{
	SetCanClose(true);
	mValidationSettings = VulkanValidationSettings::Load();
}
