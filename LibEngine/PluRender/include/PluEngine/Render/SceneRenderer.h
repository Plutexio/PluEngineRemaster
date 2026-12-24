//
// Created by Plutex on 12/1/26.
//

#ifndef PLUENGINE_SCENERENDERER_H
#define PLUENGINE_SCENERENDERER_H
#include "PluBase/PluUUID.h"
#include "PluEngine/Core/Objects/EngineObject.h"
#include "SceneRenderer.generated.h"

namespace Plu
{
    struct CameraView;
    class WorldComponent;
    class StaticMeshComponent;
    class GameObjectComponent;
    class SceneWorld;

    constexpr UInt32 kDirLightViewSize = 2048;

    PLU_CLASS()
    class PLURENDER_API SceneRenderer : public EngineObject
    {
        REFLECTION_BODY_SCENERENDERER()
    private:
        ApplicationInfo* mAppInfo = nullptr;

        void SubscribeSceneEvents(TUsePointer<SceneWorld> world);
        void UnsubscribeSceneEvents(EngineObjectHandle worldHandle);

        void SceneWorldComponentDestroy(TUsePointer<SceneWorld> world, TUsePointer<GameObjectComponent> component);
        void SceneWorldComponentNew(TUsePointer<SceneWorld> world, TUsePointer<GameObjectComponent> component);

        struct SceneRenderInfo
        {
            HashMap<UInt64, TUsePointer<StaticMeshComponent>> mStaticMeshComponents;
            HashMap<UInt64, HashSet<UInt64>> mStaticMeshCompsPerMaterial;
            HashMap<UInt64, UInt64> mMaterialPerStaticMeshComp;

            void RemoveFromMaterialGroup(UInt64 componentUuid);
        };
        HashMap<EngineObjectHandle, SceneRenderInfo> mSceneRenderInfos;

        struct SceneEvents
        {
            UInt32 NewComponentEvent;
            UInt32 DestroyComponentEvent;
        };
        HashMap<EngineObjectHandle, SceneEvents> mSceneEvents;

        DynamicArray<PluUUIDType> mDirLightTargets;
        UInt32 mDirLightTargetsThisFrame = 0;
    public:
        SceneRenderer();
        ~SceneRenderer() override;

        void RecalculateComponent(TUsePointer<WorldComponent> component);

        void Init(ApplicationInfo* appInfo);
        void RenderScene(TUsePointer<SceneWorld> world, DynamicArray<std::pair<UInt64, CameraView>>* views, float deltaTime);
        void EndFrame();
        void Shutdown();
    };
}

#endif //PLUENGINE_SCENERENDERER_H
