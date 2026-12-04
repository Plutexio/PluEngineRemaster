//
// Created by Plutex on 12/1/26.
//

#ifndef PLUENGINE_SCENERENDERER_H
#define PLUENGINE_SCENERENDERER_H
#include "PluEngine/Core/Objects/EngineObject.h"
#include "SceneRenderer.generated.h"

namespace Plu
{
    class WorldComponent;
    class StaticMeshComponent;
    class GameObjectComponent;
    class SceneWorld;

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

        HashMap<UInt64, std::tuple<Int32, Int32, Int32>> mObjectScRtLcEvents;

        struct SceneEvents
        {
            UInt32 NewComponentEvent;
            UInt32 DestroyComponentEvent;
        };
        HashMap<EngineObjectHandle, SceneEvents> mSceneEvents;
    public:
        SceneRenderer();
        ~SceneRenderer() override;

        void RecalculateComponent(TUsePointer<WorldComponent> component);

        void Init(ApplicationInfo* appInfo);
        void RenderScene(TUsePointer<SceneWorld> world, float deltaTime);
        void Shutdown();
    };
}

#endif //PLUENGINE_SCENERENDERER_H
