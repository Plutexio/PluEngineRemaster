//
// Created by Plutex on 12/1/26.
//

#include "PluEngine/Render/SceneRenderer.h"

#include "PluEngine/AssetCore/EngineAssetManager.h"
#include "PluEngine/AssetTypes/ShaderInfo/ShaderInfo.h"
#include "PluEngine/Core/ApplicationInfo.h"
#include "PluEngine/Core/Objects/EngineObjectManager.h"
#include "PluEngine/Gameplay/GameClient.h"
#include "PluEngine/Gameplay/GameLocalPlayer.h"
#include "PluEngine/Gameplay/Objects/Lights/DirectionalLight.h"
#include "PluEngine/Gameplay/Scenes/SceneManager.h"
#include "PluEngine/Gameplay/Scenes/SceneWorld.h"
#include "PluEngine/Platform/Window.h"
#include "PluEngine/Render/Components/InstancedStaticMeshComponent.h"
#include "PluEngine/Render/Components/SkeletalMeshComponent.h"
#include "PluEngine/Render/Components/StaticMeshComponent.h"
#include "PluEngine/Render/GraphicsAPIController.h"
#include "PluEngine/Render/RenderStructs.h"
#include "PluEngine/Render/RenderTarget.h"
#include "PluEngine/Render/Shaders/ShaderManager.h"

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
    mSceneRenderInfos.Remove(worldHandle);
}

void Plu::SceneRenderer::SceneRenderInfo::RemoveFromMaterialGroup(UInt64 componentUuid)
{
    const UInt64* materialUuid = mMaterialPerStaticMeshComp.Find(componentUuid);
    if (!materialUuid) return;
    if (HashSet<UInt64>* components = mStaticMeshCompsPerMaterial.Find(*materialUuid)) {
        components->Remove(componentUuid);
        if (components->IsEmpty()) mStaticMeshCompsPerMaterial.Remove(*materialUuid);
    }
    mMaterialPerStaticMeshComp.Remove(componentUuid);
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
    renderInfo->RemoveFromMaterialGroup(component->Uuid);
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
    if (component->GetClass()->IsDerivedOfOrSame(StaticMeshComponent::GetStaticClass())) {
        renderInfo->mStaticMeshComponents.Insert(component->Uuid, component);
        component->SubscribeToEvent("MaterialChanged", [component, this](void*) {
            RecalculateComponent(component);
        });
        component->SubscribeToEvent("StaticMeshChanged", [component, this](void*) {
            RecalculateComponent(component);
        });
    }
    RecalculateComponent(component);
}

Plu::SceneRenderer::SceneRenderer() = default;

Plu::SceneRenderer::~SceneRenderer() = default;

void Plu::SceneRenderer::RecalculateComponent(TUsePointer<WorldComponent> component)
{
    SceneRenderInfo* renderInfo = &mSceneRenderInfos[component->GetParentGameObject()->GetWorld()->GetObjectHandle()];
    if (component->GetClass()->IsDerivedOfOrSame(StaticMeshComponent::GetStaticClass())) {
        renderInfo->RemoveFromMaterialGroup(component->Uuid);
        TUsePointer<StaticMeshComponent> staticMeshComponent = component;
        TUsePointer<MaterialInfo> material = staticMeshComponent->GetMaterial();
        if (!material) return;
        renderInfo->mMaterialPerStaticMeshComp[component->Uuid] = material->Uuid;
        renderInfo->mStaticMeshCompsPerMaterial[material->Uuid].Insert(component->Uuid);
    }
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
    renderView->Visualize = world->GetDebugDraw()->Visualize;

    SceneRenderInfo* renderInfo = &mSceneRenderInfos[world->GetObjectHandle()];
    for (std::pair<UInt64, HashSet<UInt64>>& material: renderInfo->mStaticMeshCompsPerMaterial) {
        for (UInt64& comp : material.second) {
            RenderItem renderItem = {};
            TUsePointer<StaticMeshComponent> staticMeshComponent = renderInfo->mStaticMeshComponents[comp];
            if (!staticMeshComponent->GetStaticMesh()) continue;
            renderItem.Mesh = staticMeshComponent->GetStaticMesh()->Uuid;
            if (!mAppInfo->AppGraphicsApiController->IsMeshLoaded(staticMeshComponent->GetStaticMesh())) {
                mAppInfo->AppGraphicsApiController->LoadMesh(staticMeshComponent->GetStaticMesh());
            }
            if (staticMeshComponent->GetMaterial()) {
                if (staticMeshComponent->GetMaterial()->MaterialShader) {
                    renderItem.Material = staticMeshComponent->GetMaterial()->Uuid;
                    TUsePointer<ShaderInfo> shaderInfo = mAppInfo->AppAssetManager->GetAssetData(staticMeshComponent->GetMaterial()->MaterialShader->Uuid);
                    mAppInfo->AppShaderManager->LoadShader(shaderInfo);
                    mAppInfo->AppShaderManager->ResolveMaterial(staticMeshComponent->GetMaterial());
                }
            }
            UInt64 idx = renderView->Instances.Size();
            renderItem.FirstInstance = idx;
            renderView->Instances.PushBack(staticMeshComponent->GetWorldMatrix());
            renderItem.InstanceCount = 1;
            renderView->OpaqueItems.PushBack(renderItem);
        }
    }
    TUsePointer<DirectionalLight> dirLight = world->GetSceneDirectionalLight();
    renderView->DirLightPresent = dirLight.IsValid();
    bool dirLightRequired = false;
    if (dirLight.IsValid()) {
        for (auto view : *views) {
            if (view.second.Options.RenderShadows) {
                dirLightRequired = true;
                break;
            }
        }
    }
    if (dirLight) {
        renderView->DirLightDirection = dirLight->GetObjectForwardVector();
        renderView->DirLightColor = dirLight->GetLightColor() * dirLight->GetLightIntensity();
    }
    if (dirLightRequired) {
        UInt32 idx = mDirLightTargetsThisFrame;
        mDirLightTargetsThisFrame++;
        if (mDirLightTargets.Size() < idx + 1) {
            RenderTargetInfo info{};
            info.Height = kDirLightViewSize;
            info.Width = kDirLightViewSize;
            info.Type = RenderTargetType::DEPTH;
            info.Name = String::Format("Dir Light Shadow {0}", idx);
            info.CanBeSampled = true;
            PluUUID newTargetUuid = mAppInfo->AppGraphicsApiController->CreateRenderTarget(&info);
            mDirLightTargets.PushBack(newTargetUuid);
        }
        CameraView cameraView;
        cameraView.Options.CameraPerspective = PerspectiveType::Orthographic;
        cameraView.Options.OrthoWidth = 200;
        cameraView.CalculateProjectionMatrix({kDirLightViewSize, kDirLightViewSize});
        cameraView.View = glm::inverse(
        glm::translate(Matrix4(1.0f), dirLight->GetObjectLocation()) *
        glm::mat4_cast(glm::quat(glm::radians(dirLight->GetObjectRotation()))));
        cameraView.CameraLocation = dirLight->GetObjectLocation();

        Matrix4 proj = cameraView.Projection;
        proj[1][1] *= -1;
        renderView->DirLightMatrix = proj * cameraView.View;
        renderView->View = cameraView;
        renderView->TargetID = mDirLightTargets[idx];
        renderView->DirLightTargetID = renderView->TargetID;
        mAppInfo->AppGraphicsApiController->RenderView(renderView);
    }


    for (std::pair<UInt64, CameraView> view: *views) {
        renderView->View = view.second;
        renderView->TargetID = view.first;
        mAppInfo->AppGraphicsApiController->RenderView(renderView);
    }
    delete renderView;
}
void Plu::SceneRenderer::EndFrame()
{
    mDirLightTargetsThisFrame = 0;
}

void Plu::SceneRenderer::Shutdown()
{
}
