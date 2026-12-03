//
// Created by Plutex on 12/1/26.
//

#include "PluEngine/Render/SceneRenderer.h"

#include "PluEngine/Core/ApplicationInfo.h"
#include "PluEngine/Core/Objects/EngineObjectManager.h"
#include "PluEngine/Gameplay/Scenes/SceneManager.h"
#include "PluEngine/Gameplay/Scenes/SceneWorld.h"
#include "PluEngine/Render/Components/StaticMeshComponent.h"

void Plu::SceneRenderer::SubscribeSceneEvents(TUsePointer<SceneWorld> world)
{
    SceneEvents events = {};
    events.DestroyComponentEvent = world->SubscribeToEvent("DestroyComponent", [this](void* data) {
        TUsePointer<GameObjectComponent>* oldComponent = static_cast<TUsePointer<GameObjectComponent> *>(data);
        SceneWorldComponentDestroy(oldComponent->GetRaw()->GetParentGameObject()->GetWorld(), *oldComponent);
    });
    events.NewComponentEvent = world->SubscribeToEvent("NewComponent", [this](void* data) {
        TUsePointer<GameObjectComponent>* newComponent = static_cast<TUsePointer<GameObjectComponent> *>(data);
        SceneWorldComponentNew(newComponent->GetRaw()->GetParentGameObject()->GetWorld(), *newComponent);
    });
    mSceneEvents[world->GetObjectHandle()] = events;
}

void Plu::SceneRenderer::UnsubscribeSceneEvents(EngineObjectHandle worldHandle)
{
    mSceneEvents.Remove(worldHandle);
}

void Plu::SceneRenderer::SceneWorldComponentDestroy(TUsePointer<SceneWorld> world,
    TUsePointer<GameObjectComponent> component)
{
    SceneRenderInfo* renderInfo = mSceneRenderInfos[world->GetObjectHandle()];
    if (component->GetClass()->IsDerivedOfOrSame(StaticMeshComponent::GetStaticClass())) {
        renderInfo->StaticMeshComponents.Remove(component->Uuid);
    }
}

void Plu::SceneRenderer::SceneWorldComponentNew(TUsePointer<SceneWorld> world,
                                                TUsePointer<GameObjectComponent> component)
{
    SceneRenderInfo* renderInfo = mSceneRenderInfos[world->GetObjectHandle()];
    if (component->GetClass()->IsDerivedOfOrSame(StaticMeshComponent::GetStaticClass())) {
        renderInfo->StaticMeshComponents.Insert(component->Uuid, component);
    }
}

Plu::SceneRenderer::SceneRenderer() = default;

Plu::SceneRenderer::~SceneRenderer() = default;

void Plu::SceneRenderer::Init(ApplicationInfo *appInfo)
{
    mAppInfo = appInfo;

    mAppInfo->AppScenesManager->SubscribeToEvent("NewWorld", [this](void* data) {
        EngineObjectHandle* hdl = static_cast<EngineObjectHandle*>(data);
        SubscribeSceneEvents(mAppInfo->AppObjectManager->GetObjectAsUser<SceneWorld>(*hdl));
    });
    mAppInfo->AppScenesManager->SubscribeToEvent("UnloadWorld", [this](void* data) {
        EngineObjectHandle* hdl = static_cast<EngineObjectHandle*>(data);
        UnsubscribeSceneEvents(*hdl);
    });
}

void Plu::SceneRenderer::RenderScene(TUsePointer<SceneWorld> world, float deltaTime)
{

}

void Plu::SceneRenderer::Shutdown()
{
}
