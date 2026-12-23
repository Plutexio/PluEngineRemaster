//
// Created by Plutex on 5/29/26.
//

#ifndef PLUENGINE_SCENEWORLD_H
#define PLUENGINE_SCENEWORLD_H
#include "PluEngine/Core.h"
#include "PluEngine/Core/Objects/EngineObject.h"
#include "SceneWorld.generated.h"
#include "PluEngine/Gameplay/Controller.h"
#include "PluEngine/Gameplay/GameMode.h"
#include "PluEngine/Gameplay/RaycastInfo.h"
#include "PluEngine/Gameplay/Debug/DebugDrawAdapter.h"

namespace Plu
{
	class ParticleSpawnerComponent;
	struct ParticleSystem;
	class CameraComponent;
	class DirectionalLight;
	class SpotLight;
	class IRenderable;
	struct SceneInfo;
	class GameClient;
	class PhysicsWorld;

	PLU_CLASS(PyExport)
	class PLUGAMEPLAY_API SceneWorld final : public EngineObject
	{
		REFLECTION_BODY_SCENEWORLD()
	protected:
		HashMap<UInt64, TOwningPointer<GameObject>> mGameObjects;
		HashMap<UInt16, TUsePointer<Controller>> mControllers;
		DynamicArray<TUsePointer<GameObject>> mObjectsToBegin;

		DynamicArray<TOwningPointer<GameObject>> mPendingSpawns;
		bool mTickingGameObjects = false;
		DynamicArray<std::pair<TUsePointer<GameObject>, bool>> mObjectsToDestroy;

		TUsePointer<EngineObjectManager> mEngineObjectManager;
		TUsePointer<GameClient> mClient;
		TOwningPointer<PhysicsWorld> mPhysicsWorld;

		TUsePointer<GameMode> mGameMode;

		TOwningPointer<DirectionalLight> mDirectionalLight;
		HashMap<UInt64, TOwningPointer<SpotLight>> mSpotLights;

		bool mIsPlaying = false;
		bool mNewGameObjectSpawned = false;

		HashMap<String, DynamicArray<TUsePointer<GameObject>>> mGameObjectsPerClassCache;

		//Debug
		DynamicArray<float> mDebugLineVerts;   // GL_LINES,  6 floatów / wierzchołek
		DynamicArray<float> mDebugPointVerts;  // GL_POINTS, 6 floatów / wierzchołek
		float mDebugPointSize = 10.0f;
		DebugDrawAdapter mDebugDraw{&mDebugLineVerts, &mDebugPointVerts};

		friend void Controller::Possess(TUsePointer<Puppet> puppet);
		friend void Controller::Unpossess();

		TUsePointer<GameObject> SpawnGameObjectInternal(TClassPointer<GameObject> objectClass, bool generateDefaultName, const PluUUID* explicitUuid = nullptr);
	public:
		SceneWorld() = default;
		virtual ~SceneWorld() override;

		TUsePointer<SceneInfo> Info;

		bool ShowEditorGrid = true;

		bool ShowShadowCascades = false;

		PLU_FUNCTION(PyExport)
		DebugDrawAdapter* GetDebugDraw() { return &mDebugDraw; }

		PLU_PROPERTY()
		TClassPointer<GameMode> GameModeClass = TClassPointer<GameMode>(GameMode::GetStaticClass());

		void Init(const TUsePointer<EngineObjectManager> &engineObjectManager, const TUsePointer<GameClient>& client);

		void LoadGameObjects();
		void UnloadGameObjects();
		void Play();

		void HandleBeginPlay();
		void HandleDestroy();
		void FlushPendingSpawns();

		PLU_FUNCTION(PyExport)
		TUsePointer<Controller> GetControllerByID(UInt16 playerID);

		void TickScene(float deltaTime);

		void NewGameObjectComponent(const TOwningPointer<GameObjectComponent>& component);
		void DeleteGameObjectComponent(const TOwningPointer<GameObjectComponent>& component);

		PLU_FUNCTION(PyExport)
		TUsePointer<GameObject> SpawnGameObject(TClassPointer<GameObject> objectClass);

		TUsePointer<GameObject> SpawnGameObjectUnnamed(TClassPointer<GameObject> objectClass);
		TUsePointer<GameObject> SpawnGameObjectWithUuid(TClassPointer<GameObject> objectClass, PluUUID uuid);

		void DeleteGameObject(EngineObjectHandle gameObject, bool callEndPlay = true);
		void FlushPendingDestroys();

		PLU_FUNCTION(PyExport)
		void DestroyGameObject(GameObject* gameObject);

		DynamicArray<TUsePointer<GameObject>> GetAllGameObjects();
		void GetFormattedGameObjectNames(DynamicArray<String>* result);

		String MakeDefaultObjectName(TClassPointer<GameObject> objectClass);
		String MakeDefaultObjectNameFromBase(const String& base);
		[[nodiscard]] bool IsObjectNameTaken(const String& name) const;
		TUsePointer<GameObject> GetGameObjectByUUID(PluUUID uuid);

		//Getters
		PLU_FUNCTION(PyExport)
		TUsePointer<GameObject> GetGameObjectOfClass(TClassPointer<GameObject> gameObjectClass);
		PLU_FUNCTION(PyExport)
		DynamicArray<TUsePointer<GameObject>> GetAllGameObjectsOfClass(TClassPointer<GameObject> gameObjectClass);
	    PLU_FUNCTION(PyExport)
	    TUsePointer<DirectionalLight> GetSceneDirectionalLight();

		PLU_FUNCTION(PyExport)
		RaycastHitInfo ShootRaycast(const Vec3& Start, const Vec3& End, const DynamicArray<GameObject*>& IgnoredObjects = DynamicArray<GameObject*>{});
		// Same as ShootRaycast, with the end point at Start + normalize(Direction) * Length.
		PLU_FUNCTION(PyExport)
		RaycastHitInfo ShootRaycastInDirection(const Vec3& Start, const Vec3& Direction, float Length, const DynamicArray<GameObject*>& IgnoredObjects = DynamicArray<GameObject*>{});

		void JoinPlayerLocally(UInt16 playerID);
	};
}

#endif //PLUENGINE_SCENEWORLD_H
