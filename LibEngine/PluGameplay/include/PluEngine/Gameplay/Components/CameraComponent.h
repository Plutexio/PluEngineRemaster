//
// Created by Plutex on 1/19/26.
//

#ifndef PLUENGINE_CAMERACOMPONENT_H
#define PLUENGINE_CAMERACOMPONENT_H
#include "PluEngine/Gameplay/WorldComponent.h"
#include "CameraComponent.generated.h"
#include "PluEngine/Core/BoundingBox.h"

namespace Plu
{
	PLU_ENUM(PyExport, PyNamespace=Plu)
	enum class PerspectiveType
	{
		Perspective,
		Orthographic
	};

	PLU_STRUCT(PyExport)
	struct PLUGAMEPLAY_API CameraOptions
	{
		REFLECTION_BODY_CAMERAOPTIONS()

		PLU_PROPERTY(PyExport)
		PerspectiveType CameraPerspective;

		PLU_PROPERTY(PyExport)
		float OrthoWidth = 100;

		PLU_PROPERTY(PyExport)
		float FieldOfView = 45;

		[[nodiscard]] Matrix4 GetProjectionMatrix(int width, int height) const;

	    //Some other Settings
	    bool RenderShadows = true; //For a debug view or something
	};

	PLU_STRUCT()
	struct PLUGAMEPLAY_API CameraView
	{
		REFLECTION_BODY_CAMERAVIEW()

		CameraOptions Options;
		Matrix4 View = Matrix4(1.0f);
		Matrix4 Projection = Matrix4(1.0f);
	    bool ProjectionCalculated = false;
	    Vec3 CameraLocation;

		void CalculateProjectionMatrix(IVec2 size);
	};

	PLU_INTERFACE()
	class PLUGAMEPLAY_API ICamera
	{
	public:
		virtual ~ICamera() = default;
		virtual CameraOptions* GetCameraOptions() = 0;
		virtual Vec3 GetCameraLocation() = 0;
		virtual Vec3 GetCameraRotation() = 0;
		CameraView GetCameraView();
		virtual TUsePointer<SceneWorld> GetCameraWorld() = 0;
	};

	PLU_CLASS(PyExport)
	class PLUGAMEPLAY_API CameraComponent final : public WorldComponent, public ICamera
	{
		REFLECTION_BODY_CAMERACOMPONENT()
	public:
		CameraComponent() = default;
		~CameraComponent() override = default;

		void OnUpdate(float deltaTime) override;
		void OnBeginPlay() override;
		void OnEndPlay() override;

		PLU_PROPERTY(PyExport)
		CameraOptions Options;

		Vec3 GetCameraLocation() override;
		CameraOptions *GetCameraOptions() override;
		Vec3 GetCameraRotation() override;
		TUsePointer<SceneWorld> GetCameraWorld() override;
	};
}

#endif //PLUENGINE_CAMERACOMPONENT_H