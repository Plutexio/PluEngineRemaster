//
// Created by Plutex on 2026-03-05.
//

#include "StaticMeshViewportPanel.h"
#include "PluEngine/AssetCore/EngineAssetManager.h"
#include "PluEngine/AssetTypes/MeshBounds.h"

#include "../../../LibEngine/PluRender/include/PluEngine/Render/Components/StaticMeshComponent.h"
#include "EditorAppContext.h"
#include "Managers/Scene/EditorCamera.h"
#include "PluEngine/Application.h"
#include "PluEngine/AssetTypes/StaticMesh/StaticMesh.h"
#include "PluEngine/Core/BoundingBox.h"
#include "PluEngine/Gameplay/InputManager.h"
#include "PluEngine/Gameplay/Scenes/SceneManager.h"
#include "PluEngine/Gameplay/Scenes/SceneWorld.h"
#include "PluEngine/Physics/JoltIntializer.h"
#include "PluEngine/Physics/PhysicsWorld.h"
#include "PluEngine/Render/GraphicsAPIController.h"
#include "PluEngine/Render/RenderTarget.h"
#include "StaticMeshViewport.h"

extern Plu::ApplicationInfo* gApplicationInfo;
extern Plu::EditorAppContext* gEditorAppContext;

Plu::String Plu::StaticMeshViewportPanel::GetPanelName()
{
	return "Viewport";
}

namespace
{
	// Fits the shared editor camera to the mesh's bounds (same helper the scene's "Fit In View"
	// and the skeletal mesh viewport use). Returns false while the mesh has no vertices yet, so
	// the caller can keep the framing request pending across async loads.
	bool FrameCameraToMesh(Plu::StaticMeshViewport* viewport, ImVec2 imageSize)
	{
		using namespace Plu;
		TUsePointer<EditorMeshObject> meshObject = viewport->PreviewMesh;
		if (!meshObject || !meshObject->MeshComponent) return false;
		StaticMeshComponent* component = meshObject->MeshComponent.GetRaw();
		TUsePointer<StaticMesh> staticMesh = component->GetStaticMesh();
		if (!staticMesh || staticMesh->StaticMeshData.Vertices.IsEmpty()) return false;

		EditorSceneCamera* camera = gEditorAppContext->EditorSceneCamera.GetRaw();
		if (!camera) return false;
		viewport->ClaimEditorCamera();

		BoundingBox box = CreateBoundingBoxForStaticMesh(staticMesh.GetRaw());
		const Vec3 newLoc = box.FitCamera(meshObject->GetObjectLocation(), camera->GetCameraRotation(),
		                                  Vec2(imageSize.x, imageSize.y), camera->GetCameraOptions()->FieldOfView);
		camera->SetCameraLocation(newLoc);
		return true;
	}
}

void Plu::StaticMeshViewportPanel::EnsureRenderTargetFits(ImVec2 imageSize)
{
	const ImVec2 framebufferScale = ImGui::GetIO().DisplayFramebufferScale;
	const IVec2 targetSize(
		std::max(1, static_cast<int>(std::lround(imageSize.x * framebufferScale.x))),
		std::max(1, static_cast<int>(std::lround(imageSize.y * framebufferScale.y))));
	if (mRenderTargetID == 0) {
		RenderTargetInfo targetInfo{};
		targetInfo.Type = RenderTargetType::COLOR3;
		targetInfo.Name = "Static Mesh Viewport";
		targetInfo.Width = targetSize.x;
		targetInfo.Height = targetSize.y;
		mRenderTargetID = gApplicationInfo->AppGraphicsApiController->CreateRenderTarget(&targetInfo);
	} else if (targetSize != mRenderTargetSize) {
		gApplicationInfo->AppGraphicsApiController->ResizeRenderTarget(mRenderTargetID, targetSize.x, targetSize.y);
	}
	mRenderTargetSize = targetSize;
}

void Plu::StaticMeshViewportPanel::OnClosed()
{
	if (mRenderTargetID == 0) return;
	gApplicationInfo->AppGraphicsApiController->ReleaseRenderTarget(mRenderTargetID);
	mRenderTargetID = 0;
}

void Plu::StaticMeshViewportPanel::OnOpened()
{
	PLU_INFO("Mesh Viewport Opened!");
	TUsePointer<StaticMeshViewport> parentMeshViewport = DynamicCast<StaticMeshViewport>(GetParentViewport());
	TUsePointer<StaticMeshComponent> meshComponent = parentMeshViewport->PreviewMesh->MeshComponent;
	meshComponent->SetStaticMesh(gApplicationInfo->AppAssetManager->GetAssetData(GetParentViewport()->GetAssetDescriptor()));
	meshComponent->SetMaterial(parentMeshViewport->Material);
}

void Plu::StaticMeshViewportPanel::OnUpdate(float deltaTime)
{
	if (BeginPanel())
	{
		TUsePointer<StaticMeshViewport> parentMeshViewport = DynamicCast<StaticMeshViewport>(GetParentViewport());

		JoltPhysics::GetPhysicsWorldBySceneHandle(parentMeshViewport->PreviewWorld->GetObjectHandle())->OnUpdate(deltaTime, false);

		if (parentMeshViewport->CollisionDirty)
		{
			TUsePointer<StaticMesh> staticMesh = gApplicationInfo->AppAssetManager->GetAssetData(GetParentViewport()->GetAssetDescriptor());
			// if (overlayPhysics)
			// 	overlayPhysics->InvalidateMeshCollisionCache(staticMesh.GetRaw()); TODO
			parentMeshViewport->CollisionDirty = false;
		}

		const ImVec2 availableSize = ImGui::GetContentRegionAvail();
		const ImVec2 imageSize(std::max(1.0f, availableSize.x), std::max(1.0f, availableSize.y));
		EnsureRenderTargetFits(imageSize);

		const ImVec2 pos = ImGui::GetCursorScreenPos();
		ImGui::Image(gApplicationInfo->AppGraphicsApiController->GetImGuiTexture(mRenderTargetID, RenderTargetChannel::RGB), imageSize);

		bool hovered = ImGui::IsMouseHoveringRect(pos, ImVec2(pos.x + imageSize.x, pos.y + imageSize.y));

		// Fit the camera to the mesh on request; keep it pending until the mesh has vertices.
		if (parentMeshViewport->NeedsFraming && FrameCameraToMesh(parentMeshViewport.GetRaw(), imageSize)) {
			parentMeshViewport->NeedsFraming = false;
		}
		if (hovered && parentMeshViewport->OwnsEditorCamera()) {
			gEditorAppContext->EditorSceneCamera->OnUpdate(deltaTime);
		}

		gApplicationInfo->AppScenesManager->RequestCameraRender(
			parentMeshViewport->PreviewWorld, parentMeshViewport->GetCameraState().View, mRenderTargetID);
	}
	EndPanel();
}
