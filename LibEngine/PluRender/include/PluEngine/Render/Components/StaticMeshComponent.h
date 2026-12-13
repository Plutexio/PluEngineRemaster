//
// Created by Plutex on 1/19/26.
//

#ifndef PLUENGINE_STATICMESHCOMPONENT_H
#define PLUENGINE_STATICMESHCOMPONENT_H
#include "PluEngine/Gameplay/WorldComponent.h"
#include "StaticMeshComponent.generated.h"
#include "PluEngine/AssetTypes/StaticMesh/StaticMesh.h"

namespace Plu
{
	struct MaterialInfo;
	struct StaticMesh;
	PLU_CLASS(PyExport)
	class PLUGAMEPLAY_API StaticMeshComponent : public WorldComponent
	{
		REFLECTION_BODY_STATICMESHCOMPONENT()
	public:
		StaticMeshComponent() = default;
		~StaticMeshComponent() override = default;

		PLU_PROPERTY(Setter=SetStaticMesh, Getter=GetStaticMesh)
		TUsePointer<StaticMesh> StaticMeshToDisplay;

		PLU_PROPERTY(Setter=SetMaterial, Getter=GetMaterial)
		TUsePointer<MaterialInfo> Material;
		
		BoundingBox MeshBoundingBox;
		bool MeshBoundingBoxComputed = false;

		PLU_PROPERTY(PyExport)
		bool CastsShadow = true;

		PLU_FUNCTION(PyExport)
		TUsePointer<StaticMesh> GetStaticMesh();
		PLU_FUNCTION(PyExport)
		void SetStaticMesh(TUsePointer<StaticMesh> staticMesh);

		PLU_FUNCTION(PyExport)
		TUsePointer<MaterialInfo> GetMaterial();
		PLU_FUNCTION(PyExport)
		void SetMaterial(TUsePointer<MaterialInfo> material);

		//Rendering
		Matrix4 GetRenderMatrix();

		void GetWorldBoundingSphere(Vec3& outCenter, float& outRadius);
		void SetMeshBoundingBox(const BoundingBox& boundingBox);

	private:
		Vec3 mWorldBoundsCenter = Vec3(0.0f);
		float mWorldBoundsRadius = 0.0f;
		UInt32 mWorldBoundsVersion = 0;

	protected:
		void OnRelativeTransformChanged() override;
	};
}

#endif //PLUENGINE_STATICMESHCOMPONENT_H
