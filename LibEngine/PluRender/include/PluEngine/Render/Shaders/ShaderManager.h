//
// Created by Plutex on 11/28/26.
//

#ifndef PLUENGINE_SHADERMANAGER_H
#define PLUENGINE_SHADERMANAGER_H

#include <shader-slang/slang.h>
#include <shader-slang/slang-com-ptr.h>

#include "PluBase/PluUUID.h"
#include "PluEngine/Core.h"
#include "PluEngine/Core/Objects/EngineObject.h"
#include "PluEngine/Render/GraphicsAPIController.h"
#include "PluSTL/Concurrent/ConcurrentArray.h"
#include "PluSTL/Concurrent/ConcurrentHashSet.h"
#include "PluSTL/Concurrent/ConcurrentQueue.h"
#include "PluSTL/PluSTL_FWD.h"
#include "ShaderManager.generated.h"
#include "efsw/efsw.hpp"

namespace Plu
{
    enum class SpecialShader;
    struct MaterialInfo;
    struct ShaderParameter;
    struct ShaderInfo;
    class Shader;

    PLU_CLASS()
    class PLURENDER_API ShaderManager : public EngineObject
    {
        REFLECTION_BODY_SHADERMANAGER()
    private:
        ApplicationInfo* mAppInfo = nullptr;
        HashMap<PluUUIDType, TUsePointer<ShaderInfo>> mShaderInfos;
        ConcurrentHashMap<PluUUIDType, TUsePointer<Shader>> mShaders;
        struct PendingParameterLoad
        {
            PluUUIDType ShaderUuid = 0;
            DynamicArray<ShaderParameter> Parameters;
            UInt64 BufferSize = 0;
        };

        ConcurrentHashSet<PluUUIDType> mShadersInRecompilation;
        ConcurrentQueue<PendingParameterLoad> mPendingParameterLoads;
        HashMap<PluUUIDType, HashSet<PluUUIDType>> mMaterialsThatUpdated;

        efsw::WatchID mEngineShadersWatchID;
        efsw::WatchID mProjectShadersWatchID;

        void LoadParameters(PluUUID shaderUuid, Path parametersPath);
        Path CompileShaderOnWorker(Path slangPath, ApplicationInfo* appInfo);
        static bool IsShaderCached(const Path& slangPath, const PathW& parametersPath, const Path &binaryPath, std::optional<JSON> jsonCacheInfo);
        void CompileShader(TUsePointer<Shader> shader, PluUUIDType uuid, SpecialShader specialType);
    public:
        ShaderManager();
        ~ShaderManager() override;

        void Init(ApplicationInfo* appInfo);
        void OnUpdate(float deltaTime);

        //No thread lock, can call from every thread, note that it needs to be loaded first
        void CompileShader(TUsePointer<ShaderInfo> shaderInfo);
        void ScanDirectory(Path dir) const;
        void CheckShader(Path path) const;
        void LaunchShaderUpdateWatchers(const Path& projectShaders);

        void ResolveMaterial(TUsePointer<MaterialInfo> materialInfo);

        UInt64 GetBufferSizeForShader(const PluUUID &shaderUUID) const;

        void UnloadShader(PluUUID uuid);
        bool IsShaderLoaded(PluUUID& uuid) const;
        void LoadShader(TUsePointer<ShaderInfo> shaderInfo, SpecialShader specialType = SpecialShader::NothingSpecial);
        TUsePointer<Shader> GetShader(PluUUID& uuid);
    };
}

#endif //PLUENGINE_SHADERMANAGER_H
