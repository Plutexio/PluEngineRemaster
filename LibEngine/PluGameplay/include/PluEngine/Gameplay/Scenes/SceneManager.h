//
// Created by Plutex on 5/29/26.
//

#ifndef PLUENGINE_SCENEMANAGER_H
#define PLUENGINE_SCENEMANAGER_H
#include <optional>

#include "PluEngine/Core.h"
#include "PluEngine/Core/Objects/EngineObject.h"
#include "SceneManager.generated.h"
#include "PluBase/PluUUID.h"
#include "PluEngine/PluTypes.h"
#include "PluEngine/Core/Reflection/ClassPointer.h"

namespace Plu
{
    struct CameraView;
    class IModifiableCamera;
    class GameObject;
    class WorldComponent;
    class GameClient;
    class ICamera;
    struct SceneInfo;
    class SceneWorld;
    enum class EAttachmentRule : UInt8;

    PLU_CLASS()
    class PLUGAMEPLAY_API SceneManager : public EngineObject
    {
        REFLECTION_BODY_SCENEMANAGER()
    private:
        TOwningPointer<SceneWorld> mActiveScene;
#ifdef PLU_ENGINE_EDITOR_BUILD
        TOwningPointer<SceneWorld> mOverlayScene;
        TOwningPointer<SceneWorld> mActivePIEScene;

        bool mIsInPIE = false;

        ICamera* mEditorCamera = nullptr;
#endif

        HashMap<String, TUsePointer<SceneInfo>> mRegisteredScenesByURL;

        //Helpers
        void UnloadScene(TUsePointer<SceneWorld> sceneWorld);
        void LoadScene(String url, TOwningPointer<SceneWorld>* field, bool play = true, TUsePointer<SceneWorld> cloneSource = nullptr);

        TUsePointer<EngineObjectManager> mObjectManager;
        TUsePointer<GameClient> mClient;
        TUsePointer<EngineAssetManager> mAssetManager;

        DeserializationContext MakeDeserializationContext();

        struct PendingAttachment
        {
            TUsePointer<GameObject> Object;
            UInt64 ParentUuid = 0;
            String ParentComponentName;
            String SocketName;
            EAttachmentRule Rule;
            PendingAttachment();
        };
        DynamicArray<PendingAttachment> mPendingAttachments;

        std::optional<String> mPendingWorldURL;

        // Whether `URL` names a registered scene whose asset exists.
        bool CanLoadScene(const String& URL);

        void ResolvePendingAttachments(const TUsePointer<SceneWorld>& sceneWorld);

        void DeserializeWorldComponent(DeserializationContext* dc, const JSON& j, TUsePointer<WorldComponent> parentComponent, TUsePointer<GameObject> parentObject);
        void LoadGameObjectFromJSON(DeserializationContext* dc, TUsePointer<SceneWorld> sceneWorld, const JSON& j);
        void LoadSceneFromFile(TUsePointer<SceneWorld> sceneWorld);
        void LoadSceneFromJson(TUsePointer<SceneWorld> sceneWorld, const JSON& j);

        void CloneSceneInto(TUsePointer<SceneWorld> target, TUsePointer<SceneWorld> source);
        TUsePointer<GameObject> CloneGameObjectInto(TUsePointer<SceneWorld> targetWorld, TUsePointer<GameObject> source);
        void CloneWorldComponent(TUsePointer<WorldComponent> source, TUsePointer<WorldComponent> parentComponent, TUsePointer<GameObject> targetObject);

#ifdef PLU_ENGINE_EDITOR_BUILD
        void CapturePythonReloadRiders(const TUsePointer<GameObject>& parent, const HashSet<UInt64>& victimUuids);
        UInt32 ReloadPythonComponents(DeserializationContext* dc, const TUsePointer<GameObject>& object, const DynamicArray<String>& componentClasses);
#endif

        HashMap<TUsePointer<SceneWorld>, DynamicArray<std::pair<UInt64,CameraView>>> mViewsToRender;
        friend class GraphicsApiController;
        void OnViewsRendered();
    public:
        SceneManager();
        virtual ~SceneManager() override;

        //Lifetime
        void Initialize(ApplicationInfo* appInfo);
        void OnUpdate(float deltaTime);

        //Getters
        String GetCurrentWorldName();
        TUsePointer<SceneWorld> GetCurrentWorld();

        //Rendering
        HashMap<TUsePointer<SceneWorld>, DynamicArray<std::pair<UInt64,CameraView>>>* GetViewsToRender();
        void RequestCameraRender(ICamera* camera, PluUUIDType renderTargetUUID);
        void RequestCameraRender(const TUsePointer<SceneWorld>& world, const CameraView& view, PluUUIDType renderTargetUUID);

        //Utils
        void DisconnectFromWorld();
        bool ConnectToWorld(String URL, bool startPlayOnLoad = true); //URL can be Sce-neName or IP address
        void RequestConnectToWorld(const String& URL);
        void ProcessPendingConnect();
        bool IsAnySceneOpen();
        void RegisterSceneInfo(TUsePointer<SceneInfo> sceneInfo);
        void LoadGameObjectFromJSON(TUsePointer<SceneWorld> sceneWorld, JSON j);

#ifdef PLU_ENGINE_EDITOR_BUILD
        JSON SerializeActiveScene(JSON base);
        void SaveActiveScene();

        void CreateOverlayScene();
        void UnloadOverlayScene();

        TOwningPointer<SceneWorld> CreatePreviewWorld();
        void DestroyPreviewWorld(TOwningPointer<SceneWorld>& world);

        bool EnterPIE();
        void ExitPIE();

        [[nodiscard]] bool IsInPIE() const;
        TUsePointer<SceneWorld> GetBaseSceneWorld();
        TUsePointer<SceneWorld> GetPlayedOrEditedWorld();

        void ReloadPythonInstances(const DynamicArray<String>& typeNames);

        void SetEditorRenderCamera(ICamera* camera);
        [[nodiscard]] ICamera* GetEditorRenderCamera() const;
#endif
    };

    PLU_FUNCTION()
    PLUGAMEPLAY_API TUsePointer<SceneWorld> GetCurrentWorld();

    PLU_FUNCTION()
    PLUGAMEPLAY_API void ConnectToWorld(const String &URL);
}

#endif //PLUENGINE_SCENEMANAGER_H
