//
// Created by Plutex on 2026-03-26.
//

#include "EditorCamera.h"

#include "EditorAppContext.h"
#include "EditorSettings/EditorSettings.h"
#include "EditorSettings/EditorSettingsManager.h"
#include "PluEngine/Application.h"
#include "PluEngine/PluUtils.h"
#include "PluEngine/Gameplay/InputManager.h"
#include "PluEngine/Gameplay/Scenes/SceneManager.h"
#include "PluEngine/Platform/Window.h"

extern Plu::EditorAppContext* gEditorAppContext;
extern Plu::ApplicationInfo* gApplicationInfo;

#define InputBackend gApplicationInfo->AppInputManager->GetInputBackend()

Plu::EditorSceneCamera::EditorSceneCamera()
{
	mCameraOptions.CameraPerspective = PerspectiveType::Perspective;
	mCameraOptions.FieldOfView = 50;

	mLocation = mNiceRotation = mRotation = Vec3(0);
}

void Plu::EditorSceneCamera::OnUpdate(float deltaTime)
{
	Vec3 move = Vec3(0);
	EditorSettings* settings = EditorSettingsManager::GetInstance()->GetSettings();
	if (InputBackend->GetKeyboard().IsDown(Key::W)) move += GetForwardVector(mRotation) * settings->EditorCameraMoveSpeedMultiplier;
	if (InputBackend->GetKeyboard().IsDown(Key::S)) move -= GetForwardVector(mRotation) * settings->EditorCameraMoveSpeedMultiplier;
	if (InputBackend->GetKeyboard().IsDown(Key::A)) move -= GetRightVector(mRotation) * settings->EditorCameraMoveSpeedMultiplier;
	if (InputBackend->GetKeyboard().IsDown(Key::D)) move += GetRightVector(mRotation) * settings->EditorCameraMoveSpeedMultiplier;
	move += InputBackend->GetMouse().scrollY * GetForwardVector(mRotation) * 10.0f * settings->EditorCameraScrollWheelSpeedMultiplier;
	InputBackend->SetMouseCaptured(IsDragging());
	if (InputBackend->GetMouse().IsDown(MouseButton::Middle)) {
		move += -InputBackend->GetMouse().deltaY * GetUpVector(mRotation) * settings->EditorCameraPanSpeedMultiplier;
		move += InputBackend->GetMouse().deltaX * GetRightVector(mRotation) * settings->EditorCameraPanSpeedMultiplier;
	}
	mLocation += move * mMoveSpeed * deltaTime;
	if (InputBackend->GetMouse().IsDown(MouseButton::Right)) {
		float pitch = ClampAngle(InputBackend->GetMouse().deltaY * settings->EditorCameraLookSpeedMultiplier * 0.3f + mNiceRotation.x, -89.9,89.9);
		mNiceRotation = Vec3(pitch, -InputBackend->GetMouse().deltaX * settings->EditorCameraLookSpeedMultiplier * 0.3f + mNiceRotation.y, 0.0f);
		NormalizeVec3Rotation(&mNiceRotation);
		Vec3 newPoint = GetSphericalOrbitPoint(mLocation, 5, mNiceRotation.y, mNiceRotation.x);
		mRotation = GetLookAtRotatorDegrees(mLocation, newPoint);
	}
	if (InputBackend->GetKeyboard().IsDown(Key::R)) {
		mLocation = Vec3(0);
	}
	if (InputBackend->GetKeyboard().IsDown(Key::R) && InputBackend->GetKeyboard().IsDown(Key::LeftCtrl)) {
		mRotation = Vec3(0);
		mNiceRotation = Vec3(0);
	}
}

bool Plu::EditorSceneCamera::IsDragging()
{
	return InputBackend->GetMouse().IsDown(MouseButton::Right) || InputBackend->GetMouse().IsDown(MouseButton::Middle);
}

void Plu::EditorSceneCamera::ReleaseMouseIfIdle()
{
	if (InputBackend->IsMouseCaptured() && !IsDragging()) {
		InputBackend->SetMouseCaptured(false);
	}
}

void Plu::EditorSceneCamera::SetCameraLocation(Vec3 location)
{
	mLocation = location;
}

void Plu::EditorSceneCamera::SetCameraOptions(CameraOptions *cameraOptions)
{
	if (!cameraOptions) return;
	mCameraOptions = *cameraOptions;
}

void Plu::EditorSceneCamera::SetCameraRotation(Vec3 rotation)
{
	mNiceRotation = rotation;
	NormalizeVec3Rotation(&mNiceRotation);
	Vec3 newPoint = GetSphericalOrbitPoint(mLocation, 5, mNiceRotation.y, mNiceRotation.x);
	mRotation = GetLookAtRotatorDegrees(mLocation, newPoint);
}

Vec3 Plu::EditorSceneCamera::GetHumanReadableRotation()
{
	return mNiceRotation;
}

Vec3 Plu::EditorSceneCamera::GetCameraLocation()
{
	return mLocation;
}

Plu::CameraOptions * Plu::EditorSceneCamera::GetCameraOptions()
{
	return &mCameraOptions;
}

Vec3 Plu::EditorSceneCamera::GetCameraRotation()
{
	return mRotation;
}

Plu::TUsePointer<Plu::SceneWorld> Plu::EditorSceneCamera::GetCameraWorld()
{
	return gApplicationInfo->AppScenesManager->GetCurrentWorld();
}
