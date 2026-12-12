//
// Created by Plutex on 12/1/26.
//

#include "PluEngine/Render/SceneRenderer.h"

#include "PluEngine/Core/ApplicationInfo.h"
#include "PluEngine/Core/Objects/EngineObjectManager.h"
#include "PluEngine/Gameplay/GameClient.h"
#include "PluEngine/Gameplay/GameLocalPlayer.h"
#include "PluEngine/Gameplay/Scenes/SceneManager.h"
#include "PluEngine/Gameplay/Scenes/SceneWorld.h"
#include "PluEngine/Platform/Window.h"
#include "PluEngine/Render/GraphicsAPIController.h"
#include "PluEngine/Render/RenderStructs.h"
#include "PluEngine/Render/Components/InstancedStaticMeshComponent.h"
#include "PluEngine/Render/Components/SkeletalMeshComponent.h"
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
    if (!component->GetClass()->IsDerivedOfOrSame({
        StaticMeshComponent::GetStaticClass(),
        InstancedStaticMeshComponent::GetStaticClass(),
        SkeletalMeshComponent::GetStaticClass()
    }))
        return;
    SceneRenderInfo* renderInfo = &mSceneRenderInfos[world->GetObjectHandle()];
    if (!renderInfo->mObjectScRtLcEvents.Contains(component->GetParentGameObject()->GetObjectUUID())) {
        TUsePointer<GameObject> gameObject = component->GetParentGameObject();
        gameObject->UnsubscribeFromEvent("LocationChange", std::get<2>(renderInfo->mObjectScRtLcEvents[gameObject->GetObjectUUID()]));
        gameObject->UnsubscribeFromEvent("RotationChange", std::get<1>(renderInfo->mObjectScRtLcEvents[gameObject->GetObjectUUID()]));
        gameObject->UnsubscribeFromEvent("ScaleChange", std::get<0>(renderInfo->mObjectScRtLcEvents[gameObject->GetObjectUUID()]));
        renderInfo->mObjectScRtLcEvents.Remove(gameObject->GetObjectUUID());
    }
    renderInfo->mStaticMeshComponents.Remove(component->Uuid);
}

void Plu::SceneRenderer::SceneWorldComponentNew(TUsePointer<SceneWorld> world,
                                                TUsePointer<GameObjectComponent> component)
{
    if (!component->GetClass()->IsDerivedOfOrSame({
        StaticMeshComponent::GetStaticClass(),
        InstancedStaticMeshComponent::GetStaticClass(),
        SkeletalMeshComponent::GetStaticClass()
    }))
         return;
    SceneRenderInfo* renderInfo = &mSceneRenderInfos[world->GetObjectHandle()];
    if (!renderInfo->mObjectScRtLcEvents.Contains(component->GetParentGameObject()->GetObjectUUID())) {
        TUsePointer<GameObject> gameObject = component->GetParentGameObject();
        Int32 locEvent = gameObject->SubscribeToEvent("LocationChange", [this, component](void*) {
            RecalculateComponent(component);
        });
        Int32 rotEvent = gameObject->SubscribeToEvent("RotationChange", [this, component](void*) {
            RecalculateComponent(component);
        });
        Int32 scaleEvent = gameObject->SubscribeToEvent("ScaleChange", [this, component](void*) {
            RecalculateComponent(component);
        });
        renderInfo->mObjectScRtLcEvents.Insert(gameObject->GetObjectUUID(), {scaleEvent, rotEvent, locEvent});
    }
    renderInfo->mStaticMeshComponents.Insert(component->Uuid, component);
    RecalculateComponent(component);
}

Plu::SceneRenderer::SceneRenderer() = default;

Plu::SceneRenderer::~SceneRenderer() = default;

void Plu::SceneRenderer::RecalculateComponent(TUsePointer<WorldComponent> component)
{

}

void Plu::SceneRenderer::Init(ApplicationInfo *appInfo)
{
    mAppInfo = appInfo;

    mAppInfo->AppScenesManager->SubscribeToEvent("NewWorldBeforeLoad", [this](void* data) {
        EngineObjectHandle* hdl = static_cast<EngineObjectHandle*>(data);
        SubscribeSceneEvents(mAppInfo->AppObjectManager->GetObjectAsUser<SceneWorld>(*hdl));
    });
    mAppInfo->AppScenesManager->SubscribeToEvent("UnloadWorld", [this](void* data) {
        EngineObjectHandle* hdl = static_cast<EngineObjectHandle*>(data);
        UnsubscribeSceneEvents(*hdl);
    });
}

void Plu::SceneRenderer::RenderScene(TUsePointer<SceneWorld> world, DynamicArray<std::pair<UInt64, CameraView>>* views, float deltaTime)
{
    RenderView* renderView = new RenderView();

    SceneRenderInfo* renderInfo = &mSceneRenderInfos[world->GetObjectHandle()];
    for (std::pair<UInt64, TUsePointer<StaticMeshComponent>>& staticMeshComp: renderInfo->mStaticMeshComponents) {
        RenderItem renderItem = {};
        if (!staticMeshComp.second->GetStaticMesh()) continue;
        renderItem.Mesh = staticMeshComp.second->GetStaticMesh()->Uuid;
        if (!mAppInfo->AppGraphicsApiController->IsMeshLoaded(staticMeshComp.second->GetStaticMesh())) {
            mAppInfo->AppGraphicsApiController->LoadMesh(staticMeshComp.second->GetStaticMesh());
        }
        UInt64 idx = renderView->Instances.Size();
        renderItem.FirstInstance = idx;
        renderView->Instances.PushBack(staticMeshComp.second->GetWorldMatrix());
        renderItem.InstanceCount = 1;
        renderView->OpaqueItems.PushBack(renderItem);
    }

    for (std::pair<UInt64, CameraView> view: *views) {
        renderView->View = view.second;
        renderView->TargetID = view.first;
        mAppInfo->AppGraphicsApiController->RenderView(renderView);
    }
    delete renderView;
}

void Plu::SceneRenderer::Shutdown()
{
}
