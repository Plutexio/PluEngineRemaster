//
// Created by Plutex on 1/14/26.
//

#include "SceneViewportPanel.h"
#include "PluEngine/FrameDemand.h"
#include "PluEngine/AssetCore/EngineAssetManager.h"

#include "Utils/GizmoUtils.h"
#include "EditorAppContext.h"
#include "EditorSettings/EditorSettings.h"
#include "EditorSettings/EditorSettingsManager.h"
#include "glm/gtc/type_ptr.hpp"
#include "Managers/Scene/EditorCamera.h"
#include "PluEngine/Application.h"
#include "PluEngine/AssetTypes/StaticMesh/StaticMesh.h"
#include "PluEngine/Gameplay/InputManager.h"
#include "PluEngine/Gameplay/Scenes/SceneManager.h"
#include "PluEngine/Gameplay/Scenes/SceneWorld.h"
#include "PluEngine/Gameplay/Scenes/ScenesManager.h"
#include "PluEngine/Physics/JoltIntializer.h"
#include "PluEngine/Physics/PhysicsWorld.h"
#include "PluEngine/Platform/Window.h"
#include "PluEngine/Render/GraphicsAPIController.h"
#include "PluEngine/Render/RenderTarget.h"

extern Plu::ApplicationInfo* gApplicationInfo;
extern Plu::EditorAppContext* gEditorAppContext;

Plu::SceneViewportPanel::SceneViewportPanel() {
}

Plu::SceneViewportPanel::~SceneViewportPanel()
{
	// Not in OnClosed(): that also runs when the tab is only hidden, and the Texture Viewer should
	// still be able to show the scene then.
	if (mRenderTargetID == 0 || !gApplicationInfo->AppGraphicsApiController) return;
	gApplicationInfo->AppGraphicsApiController->ReleaseRenderTarget(mRenderTargetID);
}

Plu::String Plu::SceneViewportPanel::GetPanelName()
{
	return "Viewport";
}

void Plu::SceneViewportPanel::OnClosed()
{
}

void Plu::SceneViewportPanel::OnOpened()
{
	gApplicationInfo->AppScenesManager->UnloadOverlayScene();
}

void Plu::SceneViewportPanel::OnUpdate(float deltaTime)
{
	if (BeginPanel())
	{
		TUsePointer<SceneInfo> scene = gApplicationInfo->AppAssetManager->GetAssetData(GetParentViewport()->GetAssetDescriptor());
		if (scene)
		{
			if (!gApplicationInfo->AppScenesManager->IsInPIE()) JoltPhysics::GetPhysicsWorldBySceneHandle(gApplicationInfo->AppScenesManager->GetBaseSceneWorld()->GetObjectHandle())->OnUpdate(deltaTime, false);

			ImVec2 viewportPos  = ImGui::GetCursorScreenPos();
			ImVec2 viewportSize = ImGui::GetContentRegionAvail();

			ImVec2 imageSize(std::max(1.0f, viewportSize.x), std::max(1.0f, viewportSize.y - (ImGui::GetFontSize() + 2)));
			const ImVec2 framebufferScale = ImGui::GetIO().DisplayFramebufferScale;
			const IVec2 targetSize(
				std::max(1, static_cast<int>(std::lround(imageSize.x * framebufferScale.x))),
				std::max(1, static_cast<int>(std::lround(imageSize.y * framebufferScale.y))));
			if (mRenderTargetID == 0) {
				RenderTargetInfo targetInfo{};
				targetInfo.Type = RenderTargetType::COLOR3D;
				targetInfo.Name = "Scene Viewport";
				targetInfo.Width = targetSize.x;
				targetInfo.Height = targetSize.y;
				mRenderTargetID = gApplicationInfo->AppGraphicsApiController->CreateRenderTarget(&targetInfo);
				mRenderTargetSize = targetSize;
			} else if (targetSize != mRenderTargetSize) {
				gApplicationInfo->AppGraphicsApiController->ResizeRenderTarget(mRenderTargetID, targetSize.x, targetSize.y);
				mRenderTargetSize = targetSize;
			}
			gApplicationInfo->AppScenesManager->RequestCameraRender(
				gApplicationInfo->AppScenesManager->GetPlayedOrEditedWorld(), GetParentViewport()->GetCameraState().View, mRenderTargetID);

			ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, 0.0f));
			ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 0.0f);
			ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
			ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
			if (gEditorAppContext->EditorScenesManager->IsInPIE()) {
				ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.7f, 0.5f, 0.2f, 1.0f));
			} else {
				ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
			}
			ImVec2 posAfterTB = ImGui::GetCursorScreenPos();
			posAfterTB.y += ImGui::GetFontSize() + 2;

			//TaskBar
			ImGui::Text("Gizmo");
			ImGui::SameLine();
			TypeSerializer<GizmoOperation>::EditorControl(&gEditorAppContext->EditorState.CurrentGizmoOperation, "##Gizmo Operation");
			ImGui::SameLine();
			TypeSerializer<GizmoOperationSpace>::EditorControl(&gEditorAppContext->EditorState.CurrentGizmoOperationSpace, "##Operation Space");


			if (gApplicationInfo->AppInputManager->IsKeyDown(Key::Num1) && !gApplicationInfo->AppInputManager->IsKeyDown(Key::LeftShift)) {
				gEditorAppContext->EditorState.CurrentGizmoOperation = GizmoOperation::TRANSLATE;
			}
			if (gApplicationInfo->AppInputManager->IsKeyDown(Key::Num2) && !gApplicationInfo->AppInputManager->IsKeyDown(Key::LeftShift)) {
				gEditorAppContext->EditorState.CurrentGizmoOperation = GizmoOperation::ROTATE;
			}
			if (gApplicationInfo->AppInputManager->IsKeyDown(Key::Num3) && !gApplicationInfo->AppInputManager->IsKeyDown(Key::LeftShift)) {
				gEditorAppContext->EditorState.CurrentGizmoOperation = GizmoOperation::SCALE;
			}

			if (gApplicationInfo->AppInputManager->IsKeyDown(Key::Num1) && gApplicationInfo->AppInputManager->IsKeyDown(Key::LeftShift)) {
				gEditorAppContext->EditorState.CurrentGizmoOperationSpace = GizmoOperationSpace::LOCAL;
			}
			if (gApplicationInfo->AppInputManager->IsKeyDown(Key::Num2) && gApplicationInfo->AppInputManager->IsKeyDown(Key::LeftShift)) {
				gEditorAppContext->EditorState.CurrentGizmoOperationSpace = GizmoOperationSpace::WORLD;
			}

			ImGui::SetCursorScreenPos(posAfterTB);
			ImGui::BeginChild("Viewport", imageSize ,ImGuiChildFlags_Borders);
			ImVec2 pos = ImGui::GetCursorScreenPos();
			ImTextureID id = gApplicationInfo->AppGraphicsApiController->GetImGuiTexture(mRenderTargetID);
			ImGui::Image(id ,imageSize);

			// Sterowanie kamerą tylko gdy kursor jest nad obrazem.
			if (GetParentViewport()->OwnsEditorCamera() && ImGui::IsMouseHoveringRect(pos, ImVec2(pos.x + imageSize.x, pos.y + imageSize.y))) {
				if (gEditorAppContext->EditorScenesManager->GetEditorRenderCamera()) {
					gEditorAppContext->EditorSceneCamera->OnUpdate(deltaTime);
				}
			}

			// Gizmo — poza blokiem hovera, żeby przeciąganie nie urywało się gdy kursor zjedzie z obrazu.
			if (gEditorAppContext->EditorScenesManager->GetEditorRenderCamera() &&
				gApplicationInfo->AppObjectManager->IsValid(gEditorAppContext->EditorState.SelectedGameObject)) {
				TUsePointer<GameObject> selected = gApplicationInfo->AppObjectManager->GetObjectAsUser<GameObject>(gEditorAppContext->EditorState.SelectedGameObject);

				// Matrices in locals — ImGuizmo writes through the pointers, the getters return by value.
				const EditorViewportCameraState cameraState = GetParentViewport()->GetCameraState();
				Matrix4 view  = cameraState.View.View;
				Matrix4 proj  = GetEditorCameraProjectionMatrix(cameraState.Options, imageSize.x / imageSize.y);
				Matrix4 model = selected->GetObjectWorldMatrix();

				ImGuizmo::SetOrthographic(false);
				ImGuizmo::SetDrawlist(ImGui::GetWindowDrawList());
				// Mapuj NDC->ekran na prostokąt obrazu (z letterboxingiem). Bez tego gizmo jest niewidoczne.
				ImGuizmo::SetRect(pos.x, pos.y, imageSize.x, imageSize.y);

				if (ImGuizmo::Manipulate(
						glm::value_ptr(view),
						glm::value_ptr(proj),
						PluGizmoOperationToImGuizmoOperation(gEditorAppContext->EditorState.CurrentGizmoOperation),
						PluGizmoModeToImGuizmoMode(gEditorAppContext->EditorState.CurrentGizmoOperationSpace),
						glm::value_ptr(model)) && ImGuizmo::IsUsing()) {
					// GameObject nie ma rodzica-GameObjectu => world == local; rotacja w stopniach (Euler).
					Vec3 translation(0.0f), rotation(0.0f), scale(1.0f);
					ImGuizmo::DecomposeMatrixToComponents(
						glm::value_ptr(model),
						glm::value_ptr(translation),
						glm::value_ptr(rotation),
						glm::value_ptr(scale));
					selected->SetObjectLocation(translation);
					selected->SetObjectRotation(rotation);
					selected->SetObjectScale(scale);
					PanelChangedAsset();
				}
			}
			ImGui::EndChild();
			ImGui::PopStyleColor();
			ImGui::PopStyleVar(4);
		}
	}
	EndPanel();}
