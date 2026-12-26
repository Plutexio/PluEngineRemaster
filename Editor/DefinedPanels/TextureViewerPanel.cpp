//
// Created by Plutex on 5/4/26.
//

#include "TextureViewerPanel.h"

#include <algorithm>
#include <cmath>

#include "Panels/EditorPanelManager.h"
#include "PluEngine/Application.h"
#include "PluEngine/Render/GraphicsAPIController.h"
#include "PluEngine/Timer.h"

namespace
{
	constexpr float kZoomPerWheelStep = 1.15f;

	Plu::String GetTargetLabel(const Plu::RenderTargetUIInfo& target)
	{
		return Plu::String::Format("{0} (#{1})", target.Name, static_cast<Plu::PluUUIDType>(target.UUID));
	}
}

Plu::String Plu::TextureViewerPanel::GetPanelName()
{
	return "Texture Viewer";
}

void Plu::TextureViewerPanel::OnHide()
{
}

void Plu::TextureViewerPanel::OnShow()
{
	SetCanClose(true);
}

void Plu::TextureViewerPanel::ShowRenderTarget(PluUUIDType renderTarget, bool depth)
{
	mRenderTarget = renderTarget;
	mShowDepth = depth;
	mNavigation.Fit();
}

void Plu::TextureViewerPanel::OnUpdate(float deltaTime)
{
	PLU_PROFILE_SCOPE("TextureViewerPanel::OnUpdate");
	if (BeginPanel()) {
		const DynamicArray<RenderTargetUIInfo> targets = mApplicationInfo->AppGraphicsApiController->GetRenderTargetsInfo();
		const RenderTargetUIInfo* current = nullptr;
		for (const RenderTargetUIInfo& target : targets) {
			if (target.UUID == mRenderTarget) current = &target;
		}

		DrawTargetCombo(targets, current);
		if (current) {
			if (!current->HasDepth) mShowDepth = false;
			if (!current->HasColor) mShowDepth = true;
			DrawToolbar(*current);
			DrawImage(*current);
		} else {
			ImGui::TextDisabled(mRenderTarget == 0 ? "Pick a render target to preview." : "This render target no longer exists. Pick another one.");
		}
	}
	EndPanel();
}

void Plu::TextureViewerPanel::DrawTargetCombo(const DynamicArray<RenderTargetUIInfo>& targets, const RenderTargetUIInfo* current)
{
	ImGui::SetNextItemWidth(ImGui::GetFontSize() * 16.0f);
	const String preview = current ? GetTargetLabel(*current) : String("(none)");
	if (!ImGui::BeginCombo("##Target", preview.CStr())) return;
	for (const RenderTargetUIInfo& target : targets) {
		const bool selected = &target == current;
		if (ImGui::Selectable(GetTargetLabel(target).CStr(), selected) && !selected) {
			ShowRenderTarget(target.UUID, mShowDepth);
		}
		if (selected) ImGui::SetItemDefaultFocus();
	}
	ImGui::EndCombo();
}

void Plu::TextureViewerPanel::DrawToolbar(const RenderTargetUIInfo& target)
{
	const float pixelScale = ImGui::GetIO().DisplayFramebufferScale.x;

	if (target.HasColor && target.HasDepth) {
		ImGui::SameLine();
		if (ImGui::RadioButton("Color", !mShowDepth)) mShowDepth = false;
		ImGui::SameLine();
		if (ImGui::RadioButton("Depth", mShowDepth)) mShowDepth = true;
	}

	ImGui::SameLine();
	if (ImGui::Button("Fit")) mNavigation.Fit();
	ImGui::SameLine();
	if (ImGui::Button("1:1")) mNavigation.SetZoom(1.0f / pixelScale);
	ImGui::SameLine();
	ImGui::Text("%.0f%%", mNavigation.Zoom * pixelScale * 100.0f);
	ImGui::SameLine();
	ImGui::TextDisabled("%d x %d, %s", target.Size.x, target.Size.y, mShowDepth ? target.DepthFormat.CStr() : target.ColorFormat.CStr());

	if (mShowDepth) {
		ImGui::SetNextItemWidth(ImGui::GetFontSize() * 16.0f);
		ImGui::DragFloatRange2("Range", &mDepthRange.x, &mDepthRange.y, 0.0005f, 0.0f, 1.0f, "min %.5f", "max %.5f", ImGuiSliderFlags_AlwaysClamp);
		ImGui::SetItemTooltip("Depth shown as black and as white. Camera depth is packed close to 1: raise the minimum to see it.\nCtrl+click to type a value, hold Alt to drag slower.");
		ImGui::SameLine();
		if (ImGui::Button("Reset")) mDepthRange = Vec2(0.0f, 1.0f);
	} else if (target.Type != RenderTargetType::COLOR1) {
		constexpr const char* channelNames[] = {"RGB", "R", "G", "B"};
		for (int i = 0; i < IM_ARRAYSIZE(channelNames); i++) {
			if (i > 0) ImGui::SameLine();
			const RenderTargetChannel channel = static_cast<RenderTargetChannel>(i);
			if (ImGui::RadioButton(channelNames[i], mChannel == channel)) mChannel = channel;
		}
	}
}

void Plu::TextureViewerPanel::DrawImage(const RenderTargetUIInfo& target)
{
	const ImVec2 available = ImGui::GetContentRegionAvail();
	if (available.x < 1.0f || available.y < 1.0f) return;
	constexpr ImGuiWindowFlags viewFlags = ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
	if (ImGui::BeginChild("Image", available, ImGuiChildFlags_None, viewFlags)) {
		const ImVec2 origin = ImGui::GetCursorScreenPos();
		const Vec2 viewMin(origin.x, origin.y);
		const Vec2 viewSize(available.x, available.y);
		const Vec2 imageSize(target.Size);

		mNavigation.Update(imageSize, viewSize);
		ImGui::InvisibleButton("Navigation", available, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle);
		const ImGuiIO& io = ImGui::GetIO();
		if (ImGui::IsItemActive() && (io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f)) {
			mNavigation.PanBy(Vec2(io.MouseDelta.x, io.MouseDelta.y));
		}
		if (ImGui::IsItemHovered() && io.MouseWheel != 0.0f) {
			const Vec2 cursor = Vec2(io.MousePos.x, io.MousePos.y) - viewMin - viewSize * 0.5f;
			mNavigation.ZoomAt(cursor, std::pow(kZoomPerWheelStep, io.MouseWheel));
		}

		const Vec2 min = mNavigation.GetImageMin(viewMin, viewSize, imageSize);
		const Vec2 max = min + imageSize * mNavigation.Zoom;
		ImDrawList* drawList = ImGui::GetWindowDrawList();
		if (mShowDepth) {
			mApplicationInfo->AppGraphicsApiController->DrawRenderTargetDepth(drawList, target.UUID, min, max, mDepthRange);
		} else {
			const RenderTargetChannel channel = target.Type == RenderTargetType::COLOR1 ? RenderTargetChannel::R : mChannel;
			const ImTextureID texture = mApplicationInfo->AppGraphicsApiController->GetImGuiTexture(target.UUID, channel);
			drawList->AddImage(texture, ImVec2(min.x, min.y), ImVec2(max.x, max.y));
		}
		drawList->AddRect(ImVec2(min.x - 1.0f, min.y - 1.0f), ImVec2(max.x + 1.0f, max.y + 1.0f), ImGui::GetColorU32(ImGuiCol_Border));
	}
	ImGui::EndChild();
}
