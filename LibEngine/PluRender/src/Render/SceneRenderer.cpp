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
#include "PluEngine/PluUtils.h"
#include "PluEngine/Render/Components/InstancedStaticMeshComponent.h"
#include "PluEngine/Render/Components/SkeletalMeshComponent.h"
#include "PluEngine/Render/Components/StaticMeshComponent.h"
#include "PluEngine/Render/GraphicsAPIController.h"
#include "PluEngine/Render/RenderStructs.h"
#include "PluEngine/Render/RenderTarget.h"
#include "PluEngine/Render/Shaders/ShaderManager.h"

namespace 
{
    //Emmm this is from stack overflow somewhere. Lets pretend I know how it works
    Plu::StaticArray<Vec3, 8> FrustumCorners(const Matrix4& camView, float fovY, float aspect, float zNear, float shadowDistance)
    {
        const Matrix4 proj  = glm::perspectiveRH_ZO(fovY, aspect, zNear, shadowDistance);
        const Matrix4 invVP = glm::inverse(proj * camView);

        Plu::StaticArray<Vec3, 8> out = {};
        int i = 0;
        for (float x : {-1.0f, 1.0f})
            for (float y : {-1.0f, 1.0f})
                for (float z : {0.0f, 1.0f})
                {
                    const Vec4 p = invVP * Vec4(x, y, z, 1.0f);
                    out[i++] = Vec3(p) / p.w;
                }
        return out;
    }

    struct LightMatrices
    {
        Matrix4 View;
        Matrix4 Projection;
    };
    LightMatrices LightViewProj(const Plu::StaticArray<Vec3, 8>& frustum, Vec3 lightDir, float casterDistance)
    {
        lightDir = glm::normalize(lightDir);

        Vec3 center(0.0f);
        for (const auto& c : frustum) center += c;
        center /= 8.0f;

        const Vec3 up = std::abs(lightDir.y) > 0.99f ? Vec3(0, 0, 1) : Vec3(0, 1, 0);
        const Matrix4 view = glm::lookAtRH(center - lightDir, center, up);

        Vec3 mn(std::numeric_limits<float>::max());
        Vec3 mx(std::numeric_limits<float>::lowest());
        for (const auto& c : frustum)
        {
            const Vec3 p = Vec3(view * glm::vec4(c, 1.0f));
            mn = glm::min(mn, p);
            mx = glm::max(mx, p);
        }

        mx.z += casterDistance;

        return {.View = view, .Projection = glm::orthoRH_ZO(mn.x, mx.x, mn.y, mx.y, -mx.z, -mn.z)};
    }
}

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
    if (dirLight) {
        renderView->DirLightDirection = dirLight->GetObjectForwardVector();
        renderView->DirLightColor = dirLight->GetLightColor() * dirLight->GetLightIntensity();
    }
    for (std::pair<UInt64, CameraView> view: *views) {
        if (view.second.Options.RenderShadows && dirLight.IsValid()) {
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

            IVec2 size = mAppInfo->AppGraphicsApiController->GetRenderTargetSize(view.first, true);
            auto corners = FrustumCorners(view.second.View, glm::radians(view.second.Options.FieldOfView), static_cast<float>(size.x) / static_cast<float>(size.y), kCameraNearClip, 80);
            auto lightVP = LightViewProj(corners, renderView->DirLightDirection, 200);

            CameraView cameraView;
            cameraView.Options.CameraPerspective = PerspectiveType::Orthographic;
            cameraView.Options.OrthoWidth = 200;
            cameraView.Projection = lightVP.Projection;
            cameraView.ProjectionCalculated = true;
            cameraView.View = lightVP.View;
            cameraView.CameraLocation = dirLight->GetObjectLocation();

            Matrix4 proj = cameraView.Projection;
            //proj[1][1] *= -1;
            renderView->DirLightMatrix = proj * cameraView.View;
            renderView->View = cameraView;
            renderView->TargetID = mDirLightTargets[idx];
            renderView->DirLightTargetID = renderView->TargetID;
            mAppInfo->AppGraphicsApiController->RenderView(renderView);
        }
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
