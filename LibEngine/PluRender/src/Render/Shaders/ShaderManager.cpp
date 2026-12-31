//
// Created by Plutex on 11/28/26.
//

#include "PluEngine/Render/Shaders/ShaderManager.h"

#include <mutex>

#include "efsw/efsw.hpp"
#include "PluBase/ThreadAffinity.h"
#include "PluEngine/AssetCore/EngineAssetManager.h"
#include "PluEngine/AssetTypes/Material/Material.h"
#include "PluEngine/AssetTypes/ShaderInfo/ShaderInfo.h"
#include "PluEngine/Core/ApplicationInfo.h"
#include "PluEngine/Core/DiskManager.h"
#include "PluEngine/Core/Objects/EngineObjectManager.h"
#include "PluEngine/Core/Reflection/TypeTraits.h"
#include "PluEngine/PluPaths.h"
#include "PluEngine/PluUtils.h"
#include "PluEngine/Render/GraphicsAPIController.h"
#include "PluEngine/Render/Shaders/Shader.h"
#include "PluEngine/Render/Shaders/ShaderCacheAdapter.h"
#include "PluEngine/ThreadPool/ThreadPool.h"
#include "PluEngine/Vulkan/VulkanGraphicsController.h"
#include "PluSTL/Path/FSUtils.h"
#include "PluSTL/Pointers/ThreadObjectCreation.h"

thread_local Slang::ComPtr<slang::IGlobalSession> gSlangGlobalSession;
thread_local DynamicArray<slang::TargetDesc> gSlangTargets;
thread_local DynamicArray<slang::CompilerOptionEntry> gSlangCompilerOptions;
thread_local Slang::ComPtr<slang::ISession> gSlangSession;

static std::mutex gShaderTimestampsMutex;

static std::optional<JSON> LoadShaderTimestamps(const Plu::PathW& timestampsPath)
{
    std::lock_guard lock(gShaderTimestampsMutex);
    return Plu::DiskManager::LoadJson(timestampsPath);
}

static void UpdateShaderTimestamps(const Plu::PathW& timestampsPath, const JSON& shaderEntries)
{
    std::lock_guard lock(gShaderTimestampsMutex);
    JSON timestamps = Plu::DiskManager::LoadJson(timestampsPath).value_or(JSON::object());
    timestamps.update(shaderEntries);
    Plu::DiskManager::SaveJson(timestampsPath.ToString(), timestamps);
}

static void LogShaderDiagnostics(const Plu::Path& slangPath, slang::IBlob* diagnostics, bool failed)
{
    const char* message = diagnostics ? static_cast<const char*>(diagnostics->getBufferPointer()) : "no diagnostics";
    if (failed) {
        PLU_CORE_ERROR("Shader compilation error in {}: {}", slangPath.ToString(), message);
    } else if (diagnostics) {
        PLU_CORE_WARN("Shader compilation warning in {}: {}", slangPath.ToString(), message);
    }
}

void InitWorkerThread()
{
    slang::createGlobalSession(gSlangGlobalSession.writeRef());
    gSlangTargets.PushBack(slang::TargetDesc{
        .format = SLANG_SPIRV,
        .profile = gSlangGlobalSession->findProfile("spirv_1_5")
    });
    gSlangCompilerOptions.PushBack(slang::CompilerOptionEntry{
        slang::CompilerOptionName::EmitSpirvDirectly,
        slang::CompilerOptionValue{
            .kind = slang::CompilerOptionValueKind::Int,
            .intValue0 = 1
        }
    });
}

void CreateNewSession()
{
    gSlangSession = nullptr;

    slang::SessionDesc sessionDesc{};
    sessionDesc.targets = gSlangTargets.Data();
    sessionDesc.targetCount = gSlangTargets.Size();
    sessionDesc.defaultMatrixLayoutMode = SLANG_MATRIX_LAYOUT_COLUMN_MAJOR;
    sessionDesc.compilerOptionEntries = gSlangCompilerOptions.Data();
    sessionDesc.compilerOptionEntryCount = gSlangCompilerOptions.Size();
    sessionDesc.searchPathCount = 1;
    const Plu::String shadersDir = Plu::GetEngineResourcesDir().Append(L"EngineAssets/Shaders").ToString().ToNarrow();
    DynamicArray<const char*> paths = { shadersDir.CStr() };
    sessionDesc.searchPaths = paths.Data();

    gSlangGlobalSession->createSession(sessionDesc, gSlangSession.writeRef());
}

static constexpr int kShaderParametersCacheVersion = 2;

static bool IsShaderParametersCacheCurrent(const JSON& paramsJson)
{
    return paramsJson.is_object()
        && paramsJson.value("Version", 0) == kShaderParametersCacheVersion
        && paramsJson.contains("BufferSize")
        && paramsJson.contains("Parameters");
}

void Plu::ShaderManager::LoadParameters(PluUUID shaderUuid, Path parametersPath)
{
    std::optional<JSON> j = DiskManager::LoadJson(parametersPath.ToString().ToWide());
    if (!j.has_value() || !IsShaderParametersCacheCurrent(j.value())) return;
    PendingParameterLoad load;
    load.ShaderUuid = shaderUuid;
    load.BufferSize = j.value()["BufferSize"].get<UInt64>();
    TypeSerializer<DynamicArray<ShaderParameter>>::Deserialize(mAppInfo->ConstructDeserializationContext(), j.value()["Parameters"], &load.Parameters);
    mPendingParameterLoads.PushBack(std::move(load));
}

bool Plu::ShaderManager::IsShaderCached(const Path& slangPath, const PathW& parametersPath, const Path &binaryPath,
                                        std::optional<JSON> jsonCacheInfo)
{
    if (!jsonCacheInfo.has_value()) return false;
    if (jsonCacheInfo.value()[slangPath.GetStem().CStr()] != GetFileEditTime(slangPath)) return false;
    if (!FileExists(binaryPath)) return false;
    if (!FileExists(parametersPath)) return false;
    for (auto entry : jsonCacheInfo.value()[(slangPath.GetStem() + "Deps").CStr()]) {
        Path depPath = entry[0].get<Path>();
        UInt64 editTime = entry[1].get<UInt64>();
        if (!FileExists(depPath)) return false;
        if (editTime != GetFileEditTime(depPath)) return false;
    }
    return true;
}

Plu::Path Plu::ShaderManager::CompileShaderOnWorker(Path slangPath, ApplicationInfo* appInfo)
{
    if (!appInfo->AppGraphicsApiController) {
        PLU_CORE_ERROR("No Graphics API Controller! Cannot compile shaders!");
        return "";
    }

    PLU_CORE_TRACE("Compiling shader at {}", slangPath.ToString());
    if (!gSlangGlobalSession.get()) InitWorkerThread();
    CreateNewSession();

    PathW timestampsPath = ShaderCacheAdapter::GetInstance()->RequestPathForCache().ToString().ToWide();
    timestampsPath.Append(StringW::Format(L"Shader{0}Cache", appInfo->AppGraphicsApiController->APIShaderLangName().ToWide()));
    timestampsPath.Append(L"ShaderTimestamp.json");

    Path cachePath = timestampsPath.GetParentPath().ToString().ToNarrow();
    cachePath.Append(slangPath.GetStem() + PLU_BINARY_EXT);

    PathW paramsPath = ShaderCacheAdapter::GetInstance()->RequestPathForCache().ToString().ToWide();
    paramsPath /= L"ShaderParameters";
    paramsPath /= StringW::Format(L"{0}.json", slangPath.GetStem().ToWide());

    std::optional<JSON> shaderTimestamps = LoadShaderTimestamps(timestampsPath);
    if (shaderTimestamps.has_value()) {
        std::optional<JSON> cachedParams = FileExists(paramsPath) ? DiskManager::LoadJson(paramsPath) : std::nullopt;
        if (IsShaderCached(slangPath, paramsPath, cachePath, shaderTimestamps) && IsShaderParametersCacheCurrent(cachedParams)) {
            PLU_CORE_INFO("Shader already in cache. Skipping compilation");
            return cachePath;
        }
    }

    Slang::ComPtr<slang::IBlob> diagnosticsBlob;
    Slang::ComPtr shaderModule(gSlangSession->loadModuleFromSource(slangPath.GetStem().CStr(), slangPath.CStr(), nullptr, diagnosticsBlob.writeRef()));

    // Slang fills the diagnostics blob for warnings too, so only the result decides whether it failed.
    LogShaderDiagnostics(slangPath, diagnosticsBlob, !shaderModule);
    if (!shaderModule) return "";

    slang::ProgramLayout* layout = shaderModule->getLayout();
    slang::TypeReflection* type = layout->findTypeByName("ShaderParams");
    slang::TypeReflection* pointerType = type ? layout->findTypeByName("Ptr<ShaderParams>") : nullptr;
    slang::TypeLayoutReflection* pointerLayout = pointerType ? layout->getTypeLayout(pointerType) : nullptr;
    slang::TypeLayoutReflection* typeLayout = pointerLayout ? pointerLayout->getElementTypeLayout() : nullptr;
    if (type && !typeLayout) {
        PLU_CORE_ERROR("Shader {}: cannot reflect the layout of ShaderParams", slangPath.ToString());
    }
    DynamicArray<ShaderParameter> parameters;
    UInt64 parametersBufferSize = 0;
    if (typeLayout) {
        parametersBufferSize = typeLayout->getSize();

        for (UInt32 i = 0; i < typeLayout->getFieldCount(); i++) {
            slang::VariableLayoutReflection* fieldLayout = typeLayout->getFieldByIndex(i);
            slang::TypeReflection* fieldType = fieldLayout->getType();

            slang::TypeReflection::Kind kind = fieldType->getKind();

            if (kind == slang::TypeReflection::Kind::Struct) {
                //PLU_CORE_INFO("Struct Type Param {}", fieldType->getName());
                if (strcmp(fieldType->getName(), "DescriptorHandle") == 0) {
                    ShaderParameter param;
                    param.Name = fieldLayout->getName();
                    param.Size = fieldLayout->getTypeLayout()->getSize();
                    param.NumElements = 1;
                    param.Offset = static_cast<Int32>(fieldLayout->getOffset());
                    param.Type = "Texture";
                    parameters.PushBack(param);
                    PLU_CORE_INFO("Texture Handle Param {}", fieldLayout->getName());
                }
                continue;
            }

            if (kind != slang::TypeReflection::Kind::Scalar && kind != slang::TypeReflection::Kind::Vector) continue;
            Plu::String name = fieldLayout->getName();
            slang::TypeReflection::ScalarType scalarType = fieldType->getScalarType();
            UInt64 numElements = 1;
            if (kind == slang::TypeReflection::Kind::Vector) numElements = fieldType->getElementCount();
            UInt64 offset = fieldLayout->getOffset();

            StaticArray<String, 14> scalarStrings = {
                "None",
                "Void",
                "Bool",
                "Int32",
                "UInt32",
                "Int64",
                "UInt64",
                "Float16",
                "Float32",
                "Float64",
                "Int8",
                "UInt8",
                "Int16",
                "UInt16",
            };


            PLU_CORE_INFO("Shader Param {}, Type {}, numElements {}", name, scalarStrings[scalarType], numElements);
            ShaderParameter param;
            param.Name = name;
            param.Size = fieldLayout->getTypeLayout()->getSize();
            param.NumElements = static_cast<int>(numElements);
            param.Offset = static_cast<int>(offset);
            param.Type = scalarStrings[scalarType];
            parameters.PushBack(param);
        }
    }

    Slang::ComPtr<ISlangBlob> spirv;
    SlangResult res = shaderModule->getTargetCode(0, spirv.writeRef(), diagnosticsBlob.writeRef());
    bool failed = SLANG_FAILED(res) || !spirv;

    LogShaderDiagnostics(slangPath, diagnosticsBlob, failed);
    if (failed) return "";

    std::filesystem::create_directories(cachePath.GetParentPath().CStr());
    std::filesystem::create_directories(paramsPath.GetParentPath().CStr());
    Plu::BinaryFileWriter writer(cachePath);
    writer.Write(spirv->getBufferSize());
    writer.Write(spirv->getBufferPointer(), spirv->getBufferSize());
    writer.CloseFile();

    JSON newTimestamps;
    newTimestamps[slangPath.GetStem().CStr()] = Plu::GetFileEditTime(slangPath);

    newTimestamps[(slangPath.GetStem() + "Deps").CStr()] = JSON::array();
    int dependencyCount = shaderModule->getDependencyFileCount();
    for (int i = 0; i < dependencyCount; i++) {
        Path dependencyPath = shaderModule->getDependencyFilePath(i);
        if (!FileExists(dependencyPath)) continue;
        if (dependencyPath == slangPath) continue;
        newTimestamps[(slangPath.GetStem() + "Deps").CStr()].push_back({dependencyPath, GetFileEditTime(dependencyPath)});
    }

    JSON paramsJson;
    paramsJson["Version"] = kShaderParametersCacheVersion;
    paramsJson["BufferSize"] = parametersBufferSize;
    paramsJson["Parameters"] = TypeSerializer<DynamicArray<ShaderParameter>>::Serialize(&parameters);
    DiskManager::SaveJson(paramsPath.ToString(), paramsJson);

    UpdateShaderTimestamps(timestampsPath, newTimestamps);

    PLU_CORE_INFO("Shader Compiled and saved to {}", cachePath.ToNativeString());
    return cachePath;
}

Plu::ShaderManager::ShaderManager() = default;

static Plu::ShaderManager* gShaderManager = nullptr;
static Plu::TUsePointer<Plu::EngineAssetManager> gAssetManager = nullptr;

void Plu::ShaderManager::Init(ApplicationInfo *appInfo)
{
    mAppInfo = appInfo;
    gShaderManager = this;
    gAssetManager = mAppInfo->AppAssetManager;

    mAppInfo->AppAssetManager->SubscribeToEvent("LoadedAssetData", [this](void* data) {
        UInt64* assetUuid = static_cast<UInt64 *>(data);
        TUsePointer<IAssetData> assetData = mAppInfo->AppAssetManager->GetAssetData(*assetUuid);
        TUsePointer<AssetDescriptor> assetDescriptor = mAppInfo->AppAssetManager->GetAssetDescriptor(*assetUuid);
        if (!assetDescriptor->AssetType->IsDerivedOfOrSame(MaterialInfo::GetStaticClass())) return;
        TUsePointer<MaterialInfo> material = assetData;
        if (!material || !material->MaterialShader) return;
        TUsePointer<ShaderInfo> shaderInfo = mAppInfo->AppAssetManager->GetAssetData(material->MaterialShader->Uuid);
        if (!shaderInfo || !shaderInfo->ParametersLoaded) return;
        material->SyncParameters(shaderInfo->Parameters);
    });
}

void Plu::ShaderManager::CompileShader(TUsePointer<ShaderInfo> shaderInfo)
{
    if (!IsShaderLoaded(shaderInfo->Uuid)) return;
    if (mShadersInRecompilation.Contains(shaderInfo->Uuid)) return;
    mShadersInRecompilation.Insert(shaderInfo->Uuid);
    TUsePointer<Shader> shader = mShaders.FindOr(shaderInfo->Uuid, nullptr);
    if (!shader) return;
    mAppInfo->AppThreadPool->Run([shader, this, shaderInfo]() {
        CompileShader(shader, shaderInfo->Uuid, SpecialShader::NothingSpecial);
        mShadersInRecompilation.Remove(shaderInfo->Uuid);
    }, ETaskPrority::BACKGROUND);
}

void Plu::ShaderManager::CompileShader(TUsePointer<Shader> shader, PluUUIDType uuid, SpecialShader specialType)
{
    Path res = CompileShaderOnWorker(shader->GetPathToSlang(), mAppInfo);
    PathW paramsPath = ShaderCacheAdapter::GetInstance()->RequestPathForCache().ToString().ToWide();
    paramsPath /= L"ShaderParameters";
    paramsPath /= StringW::Format(L"{0}.json", shader->GetPathToSlang().GetStem().ToWide());
    LoadParameters(uuid, paramsPath.ToString().ToNarrow());
    if (res == "") return;
    shader->mPathToAPILang = res;
    mShaders.Insert(uuid, shader);
    // First, because the pipelines NewShader builds depend on the special type.
    if (specialType != SpecialShader::NothingSpecial) {
        mAppInfo->AppGraphicsApiController->LoadSpecialShader(shader, mAppInfo->AppAssetManager->GetAssetData(uuid), specialType);
    }
    mAppInfo->AppGraphicsApiController->NewShader(shader, mAppInfo->AppAssetManager->GetAssetData(uuid));
}

void Plu::ShaderManager::ScanDirectory(Path dir) const
{
    for (const auto& entry : std::filesystem::recursive_directory_iterator(dir.CStr())) {
        if (!entry.is_regular_file()) continue;
        Path slangPath = entry.path().string().c_str();
        if (slangPath.GetExtension() != ".slang") continue;
        CheckShader(slangPath);
    }
}
void Plu::ShaderManager::CheckShader(Path path) const
{
    String stem = path.GetStem();
    Path shaderDescriptorPath = path.GetParentPath() / (stem + PLU_ASSET_EXT);
    if (std::filesystem::exists(shaderDescriptorPath.CStr())) {
        mAppInfo->AppAssetManager->LoadAssetDescriptor(shaderDescriptorPath);
    } else {
        TOwningPointer<ShaderInfo> shaderInfo = CreateOwning<ShaderInfo>();
        shaderInfo->RelativePathToSlang = String::Format("./{0}", path.GetFilename());
        shaderInfo->Uuid = PluUUID();
        JSON j = TypeSerializer<TypeInfo *>::Serialize(ShaderInfo::GetStaticClass(), shaderInfo.GetRaw());
        j["uuid"] = shaderInfo->Uuid.getUUID();
        DiskManager::SaveJson(shaderDescriptorPath.ToString().ToWide(), j);
        mAppInfo->AppAssetManager->LoadAssetDescriptor(shaderDescriptorPath);
    }
}

namespace Plu
{
    class UpdateListener : public efsw::FileWatchListener
    {
    public:
        void handleFileAction(efsw::WatchID watchid, const std::string &dir, const std::string &filename, efsw::Action action, std::string oldFilename) override
        {
            switch (action) {
                case efsw::Action::Add:
                {
                    Path newFile = (dir + filename).c_str();
                    if (newFile.GetExtension() != ".slang") return;
                    gShaderManager->CheckShader(newFile);
                    return;
                }
                case efsw::Action::Delete:
                {
                    PLU_CORE_ERROR("Deletion of shaders is not officially supported! May run into strange behaviour");
                    return;
                }
                case efsw::Action::Modified:
                {
                    Path filePath = (dir + filename).c_str();
                    PLU_CORE_INFO("File changed at {}", filePath.ToString());
                    Path shaderAssetPath = filePath.GetParentPath().Append(filePath.GetStem());
                    shaderAssetPath += PLU_ASSET_EXT;
                    TUsePointer<AssetDescriptor> asset = gAssetManager->GetAssetDescriptor(shaderAssetPath);
                    if (asset) {
                        if (asset->AssetType == ShaderInfo::GetStaticClass()) {
                            if (gShaderManager->IsShaderLoaded(asset->Uuid)) {
                                gShaderManager->CompileShader(gAssetManager->GetAssetData(asset));
                            }
                        }
                    }
                    return;
                }
                case efsw::Action::Moved:
                {
                    break;
                }
            }
        }
    };

    efsw::FileWatcher* gFileWatcher = nullptr;
    UpdateListener* gUpdateListener = nullptr;
}

void Plu::ShaderManager::LaunchShaderUpdateWatchers(const Path& projectShaders)
{
    gFileWatcher = new efsw::FileWatcher();
    gUpdateListener = new UpdateListener();
    mEngineShadersWatchID = gFileWatcher->addWatch(GetEngineResourcesDir().Append(L"EngineAssets/Shaders").ToString().ToNarrow().CStr(), gUpdateListener, true);
    mProjectShadersWatchID = gFileWatcher->addWatch(projectShaders.ToString().CStr(), gUpdateListener, true);
}

Plu::ShaderManager::~ShaderManager()
{
    delete gFileWatcher;
    delete gUpdateListener;
}

void Plu::ShaderManager::OnUpdate(float deltaTime)
{
    Queue<PendingParameterLoad> results;
    mPendingParameterLoads.Drain(results);
    PendingParameterLoad result;
    while (results.TryPopFront(result)) {
        TUsePointer<ShaderInfo> info = mShaderInfos[result.ShaderUuid];
        if (!info) continue;
        info->Parameters = std::move(result.Parameters);
        info->ParametersBufferSize = result.BufferSize;
        info->ParametersLoaded = true;
        mMaterialsThatUpdated.Remove(result.ShaderUuid);
        UInt64 uuid = result.ShaderUuid;
        DispatchEvent("MaterialParametersLoaded", &uuid);
    }
    if (gFileWatcher) {
        gFileWatcher->watch();
    }
}

void Plu::ShaderManager::ResolveMaterial(TUsePointer<MaterialInfo> materialInfo)
{
    if (!materialInfo) return;
    if (!materialInfo->MaterialShader) return;
    if (!IsShaderLoaded(materialInfo->MaterialShader->Uuid)) return;
    if (!materialInfo->MaterialShader->ParametersLoaded) return;
    PluUUID shaderUUID = materialInfo->MaterialShader->Uuid;
    HashSet<PluUUIDType>* materials = mMaterialsThatUpdated.Find(shaderUUID);
    if (!materials) {
        mMaterialsThatUpdated[shaderUUID] = {materialInfo->Uuid};
    } else {
        if (materials->Contains(materialInfo->Uuid)) return;
        materials->Insert(materialInfo->Uuid);
    }
    materialInfo->SyncParameters(materialInfo->MaterialShader->Parameters);
}

UInt64 Plu::ShaderManager::GetBufferSizeForShader(const PluUUID &shaderUUID) const {
    auto info = mShaderInfos.Find(shaderUUID);
    if (!info || !*info) return 0;
    return (*info)->ParametersBufferSize;
}
void Plu::ShaderManager::UnloadShader(PluUUID uuid)
{
    if (!mShaders.Contains(uuid)) return;
    TUsePointer<Shader> shader = mShaders.FindOr(uuid, nullptr);
    shader->FreePrecompiledCode();
    mShaders.Remove(uuid);
    mShaderInfos.Remove(uuid);
    PLU_CORE_ERROR("Shader Unloaded! {}", uuid.getUUID());
}

bool Plu::ShaderManager::IsShaderLoaded(PluUUID &uuid) const
{
    return mShaderInfos.Contains(uuid);
}

void Plu::ShaderManager::LoadShader(TUsePointer<ShaderInfo> shaderInfo, SpecialShader specialType)
{
    if (IsShaderLoaded(shaderInfo->Uuid)) return;
    mShaderInfos.Insert(shaderInfo->Uuid, shaderInfo);

    EngineObjectHandle hdl = mAppInfo->AppObjectManager->CreateObject<Shader>();
    TOwningPointer<Shader> shader = mAppInfo->AppObjectManager->GetObjectAsOwner<Shader>(hdl);
    Path assetPath = mAppInfo->AppAssetManager->GetAssetPath(shaderInfo->Uuid);
    Path slangPath = FSUtils::ResolvePath(shaderInfo->RelativePathToSlang, assetPath.GetParentPath());
    shader->mPathToSlang = slangPath;
    TUsePointer<Shader> shaderUser = shader;
    mAppInfo->AppThreadPool->Run([shaderUser, this, shaderInfo, specialType]() {
        CompileShader(shaderUser, shaderInfo->Uuid, specialType);
    }, ETaskPrority::BACKGROUND);
}

Plu::TUsePointer<Plu::Shader> Plu::ShaderManager::GetShader(PluUUID &uuid)
{
    if (mShaders.Contains(uuid)) {
        return mShaders.FindOr(uuid, nullptr);
    }
    return nullptr;
}
