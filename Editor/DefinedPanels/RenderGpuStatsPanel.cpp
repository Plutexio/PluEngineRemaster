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
#include "PluEngine/Timer.h"
#include "PluEngine/Render/GraphicsAPIController.h"
#include "TextureViewerPanel.h"
#include "UI/IconsFontAwesome7.h"
#include "imgui.h"

namespace
{
	const char* GetRenderTargetTypeName(Plu::RenderTargetType type)
	{
		switch (type) {
			case Plu::RenderTargetType::COLOR1: return "COLOR1";
			case Plu::RenderTargetType::COLOR3: return "COLOR3";
			case Plu::RenderTargetType::COLOR3D: return "COLOR3D";
			case Plu::RenderTargetType::DEPTH: return "DEPTH";
		}
		return "Unknown";
	}
}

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
	PLU_PROFILE_SCOPE("RenderGpuStatsPanel::DrawRenderTargetsSection");
	ImGui::SeparatorText("Render Targets");
	DynamicArray<RenderTargetUIInfo> targets = mApplicationInfo->AppGraphicsApiController->GetRenderTargetsInfo();
	// The controller keeps targets in a hash map; without sorting, rows would jump around.
	targets.Sort([](const RenderTargetUIInfo& a, const RenderTargetUIInfo& b) {
		return static_cast<PluUUIDType>(a.UUID) < static_cast<PluUUIDType>(b.UUID);
	});

	constexpr double bytesPerMegabyte = 1024.0 * 1024.0;
	UInt64 totalBytes = 0;
	constexpr ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit;
	if (ImGui::BeginTable("RenderTargets", 7, flags)) {
		ImGui::TableSetupColumn("ID");
		ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch);
		ImGui::TableSetupColumn("Size");
		ImGui::TableSetupColumn("Type");
		ImGui::TableSetupColumn("Format");
		ImGui::TableSetupColumn("Memory");
		ImGui::TableSetupColumn("Preview");
		ImGui::TableHeadersRow();
		for (const RenderTargetUIInfo& target : targets) {
			totalBytes += target.MemoryBytes;
			const PluUUIDType id = target.UUID;
			ImGui::PushID(static_cast<int>(id));
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::Text("%llu", static_cast<unsigned long long>(id));
			ImGui::TableNextColumn();
			ImGui::TextUnformatted(target.Name.CStr());
			ImGui::TableNextColumn();
			ImGui::Text("%d x %d", target.Size.x, target.Size.y);
			ImGui::TableNextColumn();
			ImGui::TextUnformatted(GetRenderTargetTypeName(target.Type));
			ImGui::TableNextColumn();
			ImGui::Text("%s%s%s", target.ColorFormat.CStr(), target.HasColor && target.HasDepth ? " + " : "", target.DepthFormat.CStr());
			ImGui::TableNextColumn();
			ImGui::Text("%.1f MB", target.MemoryBytes / bytesPerMegabyte);
			ImGui::TableNextColumn();
			if (target.HasColor && ImGui::SmallButton("Color")) OpenInTextureViewer(id, false);
			if (target.HasColor && target.HasDepth) ImGui::SameLine();
			if (target.HasDepth && ImGui::SmallButton("Depth")) OpenInTextureViewer(id, true);
			ImGui::PopID();
		}
		ImGui::EndTable();
	}
	ImGui::Text("%d target(s), %.1f MB", static_cast<int>(targets.Size()), totalBytes / bytesPerMegabyte);
}

void Plu::RenderGpuStatsPanel::OpenInTextureViewer(PluUUIDType renderTarget, bool depth)
{
	TUsePointer<TextureViewerPanel> viewer = mEditorPanelManager->GetPanelByClass(TextureViewerPanel::GetStaticClass());
	if (viewer) {
		// Does nothing when the viewer sits in another editor window: that one has its own ImGui context.
		if (viewer->GetWindowIDToRender() == GetWindowIDToRender()) ImGui::SetWindowFocus(viewer->GetPanelName().CStr());
	} else {
		viewer = mEditorPanelManager->AddPanel<TextureViewerPanel>();
	}
	if (viewer) viewer->ShowRenderTarget(renderTarget, depth);
}

void Plu::RenderGpuStatsPanel::OnHide()
{
}

void Plu::RenderGpuStatsPanel::OnShow()
{
	SetCanClose(true);
	mValidationSettings = VulkanValidationSettings::Load();
}
