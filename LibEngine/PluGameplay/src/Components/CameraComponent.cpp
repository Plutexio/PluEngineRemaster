//
// Created by Plutex on 2026-02-11.
//
#include "PluEngine/Gameplay/Components/CameraComponent.h"

#include "PluEngine/PluUtils.h"

Matrix4 Plu::CameraOptions::GetProjectionMatrix(int width, int height) const
{
	switch (CameraPerspective) {
		case PerspectiveType::Perspective:
		{
			const float aspect = static_cast<float>(width) / static_cast<float>(height);
			const Matrix4 proj = glm::perspective(
				glm::radians(FieldOfView), aspect, kCameraNearClip, kCameraFarClip);
			return proj;
		}
		case PerspectiveType::Orthographic:
		{
			const float halfWidth = OrthoWidth / 2.0f;
			return glm::ortho(-halfWidth, halfWidth, -halfWidth, halfWidth, kCameraNearClip, kCameraFarClip);
		}
	}
	return Matrix4(1.0f);
}

void Plu::CameraView::CalculateProjectionMatrix(IVec2 size)
{
	Projection = Options.GetProjectionMatrix(size.x, size.y);
    ProjectionCalculated = true;
}

Plu::CameraView Plu::ICamera::GetCameraView()
{
	CameraView view;
	view.Options = *GetCameraOptions();
	view.View = glm::inverse(
		glm::translate(Matrix4(1.0f), GetCameraLocation()) *
		glm::mat4_cast(glm::quat(glm::radians(GetCameraRotation()))));
    view.CameraLocation = GetCameraLocation();
	return view;
}

void Plu::CameraComponent::OnUpdate(float deltaTime)
{
	WorldComponent::OnUpdate(deltaTime);
}

void Plu::CameraComponent::OnBeginPlay()
{
	WorldComponent::OnBeginPlay();
}

void Plu::CameraComponent::OnEndPlay()
{
	WorldComponent::OnEndPlay();
}

Vec3 Plu::CameraComponent::GetCameraLocation()
{
	return GetWorldLocation();
}

Plu::CameraOptions * Plu::CameraComponent::GetCameraOptions()
{
	return &Options;
}

Vec3 Plu::CameraComponent::GetCameraRotation()
{
	return GetWorldRotation();
}

Plu::TUsePointer<Plu::SceneWorld> Plu::CameraComponent::GetCameraWorld()
{
	return GetWorld();
}
