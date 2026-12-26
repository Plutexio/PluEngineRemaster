//
// Created by Plutex on 11/25/26.
//

#ifndef PLUENGINE_GRAPHICSAPICONTROLLER_H
#define PLUENGINE_GRAPHICSAPICONTROLLER_H

#include "PluEngine/Core/Objects/EngineObject.h"
#include "PluEngine/Core/Reflection/ClassPointer.h"
#include "PluEngine/Render/ImGui/ImGuiRendererBackend.h"
#include "GraphicsAPIController.generated.h"
#include "RenderStructs.h"
#include "RenderTarget.h"
#include "PluBase/PluUUID.h"

namespace Plu
{
    struct ShaderInfo;
    class SceneRenderer;
    struct SkeletalMesh;
    struct StaticMesh;
    class IWindow;
    class Shader;

    using ShaderBool = UInt32;

    struct ShaderFrameData
    {
        Matrix4 ProjectionMatrix = Matrix4(1.0f);
        Matrix4 ViewMatrix = Matrix4(1.0f);
        UInt64 Time = 0;
        float TimeF = 0.0f;
        ShaderBool HasDirLight = false;
        Vec3 DirLightDirection;
        Vec3 DirLightColor;
    };

    enum class SpecialShader
    {
        NothingSpecial = 0,
        Invalid,
        Normal,
        DepthPreview // Editor only, see DrawRenderTargetDepth
    };

    struct RenderTargetUIInfo
    {
        PluUUID UUID;
        Bool HasColor;
        Bool HasDepth;
        String Name;
        RenderTargetType Type;
        IVec2 Size;
        String ColorFormat; // Empty without a color image
        String DepthFormat; // Empty without a depth image
        UInt64 MemoryBytes; // GPU memory allocated for all images of the target
    };

    PLU_CLASS(Abstract)
    class PLURENDER_API GraphicsApiController : public EngineObject
    {
        REFLECTION_BODY_GRAPHICSAPICONTROLLER()
    protected:
        ApplicationInfo* mAppInfo = nullptr;
        TUsePointer<SceneRenderer> mSceneRenderer;
        void FinishedRenderScenes();
    public:
        GraphicsApiController() = default;
        ~GraphicsApiController() override = default;

        static TOwningPointer<GraphicsApiController> CreateApiController(const TClassPointer<GraphicsApiController> &controllerClass, ApplicationInfo *appInfo, const TUsePointer<SceneRenderer> &sceneRenderer);

        virtual bool IsReadyToRender() = 0;
        virtual String APIShaderLangName() = 0;

        virtual void NewShader(TUsePointer<Shader> shader, TUsePointer<ShaderInfo> shaderInfo) = 0;
        virtual void LoadSpecialShader(TUsePointer<Shader> shader, TUsePointer<ShaderInfo> shaderInfo, SpecialShader type) = 0;
        virtual void LoadMesh(TUsePointer<StaticMesh> staticMesh) = 0;
        virtual void LoadMesh(TUsePointer<SkeletalMesh> skeletalMesh) = 0;
        virtual PluUUID CreateRenderTarget(RenderTargetInfo *renderTargetInfo) = 0;
        virtual void ResizeRenderTarget(PluUUID renderTargetUUID, int w, int h) = 0;
        virtual void ReleaseRenderTarget(PluUUID renderTargetUUID) = 0;
        // Main thread. A depth-only target gives its depth as grayscale and ignores the channel.
        virtual ImTextureID GetImGuiTexture(PluUUIDType renderTarget, RenderTargetChannel channel = RenderTargetChannel::RGB) = 0;
        // Main thread. Adds the depth of a target to an ImGui draw list, with depth range.x..range.y
        // stretched to black..white. min/max are ImGui screen coordinates. The first call loads the
        // DepthPreview shader; nothing is drawn until it is compiled.
        virtual void DrawRenderTargetDepth(ImDrawList* drawList, PluUUIDType renderTarget, const Vec2& min, const Vec2& max, const Vec2& range) = 0;
        virtual bool IsMeshLoaded(TUsePointer<StaticMesh> staticMesh) = 0;
        virtual bool IsMeshLoaded(TUsePointer<SkeletalMesh> skeletalMesh) = 0;
        virtual DynamicArray<RenderTargetUIInfo> GetRenderTargetsInfo() = 0;

        virtual void RenderView(RenderView* renderView) = 0;

        virtual void HandleNewWindow(TUsePointer<IWindow> window) = 0;
        virtual void HandleWindowResize(TUsePointer<IWindow> window) = 0;

        virtual TOwningPointer<IImGuiRendererBackend> CreateImGuiRendererBackend() = 0;

        virtual void Init(TUsePointer<SceneRenderer> sceneRenderer) = 0;
        virtual void OnUpdate(float deltaTime) = 0;
        virtual void Shutdown() = 0;
    };
}

#endif //PLUENGINE_GRAPHICSAPICONTROLLER_H
