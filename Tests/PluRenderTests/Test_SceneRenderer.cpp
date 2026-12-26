#include "TestFramework.h"

#include "EngineRuntime.h"

#include "PluEngine/AssetTypes/Material/Material.h"
#include "PluEngine/AssetTypes/StaticMesh/StaticMesh.h"
#include "PluEngine/Core/ApplicationInfo.h"
#include "PluEngine/Core/Objects/EngineObjectManager.h"
#include "PluEngine/Gameplay/GameObject.h"
#include "PluEngine/Gameplay/Scenes/SceneManager.h"
#include "PluEngine/Gameplay/Scenes/SceneWorld.h"
#include "PluEngine/Render/Components/StaticMeshComponent.h"
#include "PluEngine/Render/GraphicsAPIController.h"
#include "PluEngine/Render/SceneRenderer.h"

extern void InitPluCoreReflection();
extern void InitPluPlatformReflection();
extern void InitPluAssetCoreReflection();
extern void InitPluAssetTypesReflection();
extern void InitPluEffectsReflection();
extern void InitPluRenderReflection();
extern void InitPluGameplayReflection();

using namespace Plu;

namespace
{
    class FakeGraphicsApiController : public GraphicsApiController
    {
    public:
        size_t LastItemCount = 0;

        bool IsReadyToRender() override { return true; }
        String APIShaderLangName() override { return ""; }
        void NewShader(TUsePointer<Shader>, TUsePointer<ShaderInfo>) override {}
        void LoadSpecialShader(TUsePointer<Shader>, TUsePointer<ShaderInfo>, SpecialShader) override {}
        void LoadMesh(TUsePointer<StaticMesh>) override {}
        void LoadMesh(TUsePointer<SkeletalMesh>) override {}
        PluUUID CreateRenderTarget(RenderTargetInfo*) override { return {}; }
        void ResizeRenderTarget(PluUUID, int, int) override {}
        void ReleaseRenderTarget(PluUUID) override {}
        ImTextureID GetImGuiTexture(PluUUIDType, RenderTargetChannel) override { return {}; }
        void DrawRenderTargetDepth(ImDrawList*, PluUUIDType, const Vec2&, const Vec2&, const Vec2&) override {}
        DynamicArray<RenderTargetUIInfo> GetRenderTargetsInfo() override { return {}; }
        bool IsMeshLoaded(TUsePointer<StaticMesh>) override { return true; }
        bool IsMeshLoaded(TUsePointer<SkeletalMesh>) override { return true; }
        void RenderView(Plu::RenderView* view) override { LastItemCount = view->OpaqueItems.Size(); }
        void HandleNewWindow(TUsePointer<IWindow>) override {}
        void HandleWindowResize(TUsePointer<IWindow>) override {}
        TOwningPointer<IImGuiRendererBackend> CreateImGuiRendererBackend() override { return nullptr; }
        void Init(TUsePointer<SceneRenderer>) override {}
        void OnUpdate(float) override {}
        void Shutdown() override {}
    };

    struct SceneRuntime : PluTest::EngineRuntime
    {
        SceneRuntime()
        {
            static const bool initialized = [] {
                InitPluCoreReflection();
                InitPluPlatformReflection();
                InitPluAssetCoreReflection();
                InitPluAssetTypesReflection();
                InitPluEffectsReflection();
                InitPluRenderReflection();
                InitPluGameplayReflection();
                return true;
            }();
            (void)initialized;
        }
    };

    struct SceneRendererFixture : SceneRuntime
    {
        TOwningPointer<EngineObjectManager> Objects = CreateOwning<EngineObjectManager>();
        TOwningPointer<FakeGraphicsApiController> Graphics = CreateOwning<FakeGraphicsApiController>();
        TOwningPointer<StaticMesh> Mesh = CreateOwning<StaticMesh>();
        TOwningPointer<MaterialInfo> Material = CreateOwning<MaterialInfo>();
        ApplicationInfo AppInfo;
        TOwningPointer<SceneManager> Scenes;
        TOwningPointer<SceneRenderer> Renderer;
        TOwningPointer<SceneWorld> World;

        SceneRendererFixture()
        {
            Scenes = Objects->GetObjectAsOwner<SceneManager>(Objects->CreateObject<SceneManager>());
            Renderer = Objects->GetObjectAsOwner<SceneRenderer>(Objects->CreateObject<SceneRenderer>());
            AppInfo.AppObjectManager = Objects;
            AppInfo.AppScenesManager = Scenes;
            AppInfo.AppGraphicsApiController = Graphics;
            Renderer->Init(&AppInfo);

            EngineObjectHandle worldHandle = Objects->CreateObject<SceneWorld>();
            World = Objects->GetObjectAsOwner<SceneWorld>(worldHandle);
            World->Init(Objects, nullptr);
            Scenes->GetObjectEventDispatcher()->Dispatch("NewWorldBeforeLoad", &worldHandle);
        }

        ~SceneRendererFixture()
        {
            EngineObjectHandle worldHandle = World->GetObjectHandle();
            World->UnloadGameObjects();
            Objects->DestroyObject(worldHandle);
            World = nullptr;
            Scenes->GetObjectEventDispatcher()->Dispatch("UnloadWorld", &worldHandle);
        }

        TUsePointer<StaticMeshComponent> AddMesh(const TUsePointer<GameObject>& object)
        {
            TUsePointer<StaticMeshComponent> component = object->AddComponent(StaticMeshComponent::GetStaticClass(), "Mesh");
            component->SetStaticMesh(Mesh);
            component->SetMaterial(Material);
            return component;
        }

        TUsePointer<GameObject> Spawn()
        {
            return World->SpawnGameObject(GameObject::GetStaticClass());
        }

        size_t RenderedItems()
        {
            DynamicArray<std::pair<UInt64, CameraView>> views;
            views.PushBack({1, CameraView{}});
            Renderer->RenderScene(World, &views, 0.0f);
            return Graphics->LastItemCount;
        }
    };
}

PLU_TEST(SceneRenderer_deleting_a_component_stops_rendering_it)
{
    SceneRendererFixture fixture;
    TUsePointer<GameObject> object = fixture.Spawn();
    TUsePointer<StaticMeshComponent> removed = fixture.AddMesh(object);
    fixture.AddMesh(object);
    PLU_CHECK_EQ(fixture.RenderedItems(), size_t(2));

    object->DeleteComponent(removed.GetRaw());

    PLU_CHECK_EQ(fixture.RenderedItems(), size_t(1));
}

PLU_TEST(SceneRenderer_deleting_an_object_stops_rendering_its_components)
{
    SceneRendererFixture fixture;
    TUsePointer<GameObject> removed = fixture.Spawn();
    TUsePointer<StaticMeshComponent> parent = fixture.AddMesh(removed);
    fixture.AddMesh(removed)->AttachTo(parent.GetRaw(), "", EAttachmentRule::KeepRelative);
    fixture.AddMesh(fixture.Spawn());
    PLU_CHECK_EQ(fixture.RenderedItems(), size_t(3));

    fixture.World->DeleteGameObject(removed->GetObjectHandle());
    fixture.World->HandleDestroy();

    PLU_CHECK_EQ(fixture.RenderedItems(), size_t(1));
}

PLU_TEST(SceneRenderer_deleting_an_object_after_its_material_is_gone)
{
    SceneRendererFixture fixture;
    TUsePointer<GameObject> removed = fixture.Spawn();
    fixture.AddMesh(removed);
    PLU_CHECK_EQ(fixture.RenderedItems(), size_t(1));

    fixture.Material = nullptr;
    fixture.World->DeleteGameObject(removed->GetObjectHandle());
    fixture.World->HandleDestroy();

    PLU_CHECK_EQ(fixture.RenderedItems(), size_t(0));
}

PLU_TEST(SceneRenderer_replacing_a_material_that_is_gone)
{
    SceneRendererFixture fixture;
    TUsePointer<StaticMeshComponent> component = fixture.AddMesh(fixture.Spawn());
    fixture.Material = CreateOwning<MaterialInfo>();

    component->SetMaterial(fixture.Material);
    PLU_CHECK_EQ(fixture.RenderedItems(), size_t(1));

    component->SetMaterial(nullptr);
    PLU_CHECK_EQ(fixture.RenderedItems(), size_t(0));
}
