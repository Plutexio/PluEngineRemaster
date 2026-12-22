//
// Created by Plutex on 11/28/26.
//

#include "PluEngine/Render/Shaders/ShaderManager.h"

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
    slang::SessionDesc sessionDesc{};
    sessionDesc.targets = gSlangTargets.Data();
    sessionDesc.targetCount = gSlangTargets.Size();
    sessionDesc.defaultMatrixLayoutMode = SLANG_MATRIX_LAYOUT_COLUMN_MAJOR;
    sessionDesc.compilerOptionEntries = gSlangCompilerOptions.Data();
    sessionDesc.compilerOptionEntryCount = gSlangCompilerOptions.Size();

    gSlangGlobalSession->createSession(sessionDesc, gSlangSession.writeRef());
}

void Plu::ShaderManager::LoadParameters(PluUUID shaderUuid, Path parametersPath)
{
    DynamicArray<ShaderParameter> parameters;
    std::optional<JSON> j = DiskManager::LoadJson(parametersPath.ToString().ToWide());
    if (!j.has_value()) return;
    TypeSerializer<DynamicArray<ShaderParameter>>::Deserialize(mAppInfo->ConstructDeserializationContext(), j.value(), &parameters);
    mPendingParameterLoads.PushBack({shaderUuid, std::move(parameters)});
}

Plu::Path Plu::ShaderManager::CompileShaderOnWorker(Path slangPath, ApplicationInfo* appInfo)
{
    if (!appInfo->AppGraphicsApiController) {
        PLU_CORE_ERROR("No Graphics API Controller! Cannot compile shaders!");
        return "";
    }

    PLU_CORE_TRACE("Compiling shader at {}", slangPath.ToString());
    if (!gSlangGlobalSession.get()) InitWorkerThread();

    PathW timestampsPath = ShaderCacheAdapter::GetInstance()->RequestPathForCache().ToString().ToWide();
    timestampsPath.Append(StringW::Format(L"Shader{0}Cache", appInfo->AppGraphicsApiController->APIShaderLangName().ToWide()));
    timestampsPath.Append(L"ShaderTimestamp.json");

    Path cachePath = timestampsPath.GetParentPath().ToString().ToNarrow();
    cachePath.Append(slangPath.GetStem() + PLU_BINARY_EXT);

    PathW paramsPath = ShaderCacheAdapter::GetInstance()->RequestPathForCache().ToString().ToWide();
    paramsPath /= L"ShaderParameters";
    paramsPath /= StringW::Format(L"{0}.json", slangPath.GetStem().ToWide());

    std::optional<JSON> shaderTimestamps = DiskManager::LoadJson(timestampsPath);
    if (shaderTimestamps.has_value()) {
        if (shaderTimestamps.value()[slangPath.GetStem().CStr()] == GetFileEditTime(slangPath) && FileExists(cachePath) && FileExists(paramsPath)) {
            PLU_CORE_INFO("Shader already in cache. Skipping compilation");
            return cachePath;
        }
    }

    Slang::ComPtr<slang::IBlob> diagnosticsBlob;
    Slang::ComPtr shaderModule(gSlangSession->loadModuleFromSource(slangPath.GetStem().CStr(), slangPath.CStr(), nullptr, diagnosticsBlob.writeRef()));

    if (diagnosticsBlob) {
        PLU_CORE_ERROR("Shader compilation error: {}", static_cast<const char*>(diagnosticsBlob->getBufferPointer()));
        return "";
    }

    slang::ProgramLayout* layout = shaderModule->getLayout();
    slang::TypeReflection* type = layout->findTypeByName("ShaderParams");
    DynamicArray<ShaderParameter> parameters;
    if (type) {
        slang::TypeLayoutReflection* typeLayout = layout->getTypeLayout(type);

        for (UInt32 i = 0; i < typeLayout->getFieldCount(); i++) {
            slang::VariableLayoutReflection* fieldLayout = typeLayout->getFieldByIndex(i);
            slang::TypeReflection* fieldType = fieldLayout->getType();

            slang::TypeReflection::Kind kind = fieldType->getKind();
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
            param.NumElements = static_cast<int>(numElements);
            param.Offset = static_cast<int>(offset);
            param.Type = scalarStrings[scalarType];
            parameters.PushBack(param);
        }
    }

    Slang::ComPtr<ISlangBlob> spirv;
    shaderModule->getTargetCode(0, spirv.writeRef(), diagnosticsBlob.writeRef());

    if (diagnosticsBlob) {
        PLU_CORE_ERROR("Shader compilation error: {}", static_cast<const char*>(diagnosticsBlob->getBufferPointer()));
        return "";
    }

    std::filesystem::create_directories(cachePath.GetParentPath().CStr());
    std::filesystem::create_directories(paramsPath.GetParentPath().CStr());
    Plu::BinaryFileWriter writer(cachePath);
    writer.Write(spirv->getBufferSize());
    writer.Write(spirv->getBufferPointer(), spirv->getBufferSize());
    writer.CloseFile();

    JSON newTimestamps;
    if (shaderTimestamps.has_value()) newTimestamps = shaderTimestamps.value();
    newTimestamps[slangPath.GetStem().CStr()] = Plu::GetFileEditTime(slangPath);
    DiskManager::SaveJson(timestampsPath.ToString(), newTimestamps);

    JSON paramsJson = TypeSerializer<DynamicArray<ShaderParameter>>::Serialize(&parameters);
    DiskManager::SaveJson(paramsPath.ToString(), paramsJson);

    PLU_CORE_INFO("Shader Compiled and saved to {}", cachePath.ToNativeString());
    return cachePath;
}

Plu::ShaderManager::ShaderManager() = default;

Plu::ShaderManager::~ShaderManager() = default;

void Plu::ShaderManager::Init(ApplicationInfo *appInfo)
{
    mAppInfo = appInfo;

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

void Plu::ShaderManager::OnUpdate(float deltaTime)
{
    Queue<std::pair<PluUUIDType, DynamicArray<ShaderParameter>>> results;
    mPendingParameterLoads.Drain(results);
    std::pair<PluUUIDType, DynamicArray<ShaderParameter>> result;
    while (results.TryPopFront(result)) {
        TUsePointer<ShaderInfo> info = mShaderInfos[result.first];
        if (!info) continue;
        info->Parameters = std::move(result.second);
        info->ParametersLoaded = true;
        mMaterialsThatUpdated.Remove(result.first);
        UInt64 uuid = result.first;
        DispatchEvent("MaterialParametersLoaded", &uuid);
    }
}

void Plu::ShaderManager::CompileShader(TUsePointer<ShaderInfo> shaderInfo)
{
    if (!IsShaderLoaded(shaderInfo->Uuid)) return;
    TUsePointer<Shader> shader = mShaders.FindOr(shaderInfo->Uuid, nullptr);
    if (!shader) return;
    mAppInfo->AppThreadPool->Run([shader, this, shaderInfo]() {
        CompileShader(shader, shaderInfo->Uuid);
    }, ETaskPrority::BACKGROUND);
}

void Plu::ShaderManager::CompileShader(TUsePointer<Shader> shader, PluUUIDType uuid)
{
    Path res = CompileShaderOnWorker(shader->GetPathToSlang(), mAppInfo);
    PathW paramsPath = ShaderCacheAdapter::GetInstance()->RequestPathForCache().ToString().ToWide();
    paramsPath /= L"ShaderParameters";
    paramsPath /= StringW::Format(L"{0}.json", shader->GetPathToSlang().GetStem().ToWide());
    LoadParameters(uuid, paramsPath.ToString().ToNarrow());
    if (res == "") return;
    shader->mPathToAPILang = res;
    mShaders.Insert(uuid, shader);
    mAppInfo->AppGraphicsApiController->NewShader(shader, mAppInfo->AppAssetManager->GetAssetData(uuid));
}

void Plu::ShaderManager::ScanDirectory(Path dir)
{
    for (auto entry : std::filesystem::recursive_directory_iterator(dir.CStr())) {
        if (!entry.is_regular_file()) continue;
        Path slangPath = entry.path().string().c_str();
        if (slangPath.GetExtension() != ".slang") continue;
        String stem = slangPath.GetStem();
        Path shaderDescriptorPath = slangPath.GetParentPath() / (stem + PLU_ASSET_EXT);
        if (std::filesystem::exists(shaderDescriptorPath.CStr())) {
            mAppInfo->AppAssetManager->LoadAssetDescriptor(shaderDescriptorPath);
        } else {
            TOwningPointer<ShaderInfo> shaderInfo = CreateOwning<ShaderInfo>();
            shaderInfo->RelativePathToSlang = String::Format("./{0}", slangPath.GetFilename());
            shaderInfo->Uuid = PluUUID();
            JSON j = TypeSerializer<TypeInfo *>::Serialize(ShaderInfo::GetStaticClass(), shaderInfo.GetRaw());
            j["uuid"] = shaderInfo->Uuid.getUUID();
            DiskManager::SaveJson(shaderDescriptorPath.ToString().ToWide(), j);
            mAppInfo->AppAssetManager->LoadAssetDescriptor(shaderDescriptorPath);
        }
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
    DynamicArray<ShaderParameter> params;
    auto info = mShaderInfos.Find(shaderUUID);
    if (!info) return 0;
    UInt64 bufferSize = 0;
    for (const ShaderParameter& param : info->GetRaw()->Parameters) {
        PrimitiveTypeInfo* primType = TypeRegistry::GetInstance()->FindPrimitiveByName(param.Type);
        if (!primType) return 0;
        UInt64 size = primType->TypeSize;
        size *= param.NumElements;
        bufferSize += size;
    }
    return bufferSize;
}

bool Plu::ShaderManager::IsShaderLoaded(PluUUID &uuid) const
{
    return mShaderInfos.Contains(uuid);
}

void Plu::ShaderManager::LoadShader(TUsePointer<ShaderInfo> shaderInfo)
{
    if (IsShaderLoaded(shaderInfo->Uuid)) return;
    mShaderInfos.Insert(shaderInfo->Uuid, shaderInfo);

    EngineObjectHandle hdl = mAppInfo->AppObjectManager->CreateObject<Shader>();
    TOwningPointer<Shader> shader = mAppInfo->AppObjectManager->GetObjectAsOwner<Shader>(hdl);
    Path assetPath = mAppInfo->AppAssetManager->GetAssetPath(shaderInfo->Uuid);
    Path slangPath = FSUtils::ResolvePath(shaderInfo->RelativePathToSlang, assetPath.GetParentPath());
    shader->mPathToSlang = slangPath;
    TUsePointer<Shader> shaderUser = shader;
    mAppInfo->AppThreadPool->Run([shaderUser, this, shaderInfo]() {
        CompileShader(shaderUser, shaderInfo->Uuid);
    }, ETaskPrority::BACKGROUND);
}

Plu::TUsePointer<Plu::Shader> Plu::ShaderManager::GetShader(PluUUID &uuid)
{
    if (mShaders.Contains(uuid)) {
        return mShaders.FindOr(uuid, nullptr);
    }
    return nullptr;
}
