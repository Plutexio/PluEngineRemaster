//
// Created by Plutex on 11/28/26.
//

#include "PluEngine/Render/Shaders/ShaderManager.h"

#include "PluEngine/PluPaths.h"
#include "PluEngine/PluUtils.h"
#include "PluEngine/Core/ApplicationInfo.h"
#include "PluEngine/Core/DiskManager.h"
#include "PluEngine/Render/Shaders/ShaderCacheAdapter.h"
#include "PluEngine/ThreadPool/ThreadPool.h"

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

void CompileShaderOnWorker(Plu::Path slangPath)
{
    PLU_CORE_TRACE("Compiling shader at {}", slangPath.ToString());
    if (!gSlangGlobalSession.get()) InitWorkerThread();

    Plu::PathW timestampsPath = Plu::ShaderCacheAdapter::GetInstance()->RequestPathForCache().ToString().ToWide();
    timestampsPath.Append(L"ShaderSpirVCache");
    timestampsPath.Append(L"ShaderTimestamp.json");

    std::optional<JSON> shaderTimestamps = Plu::DiskManager::LoadJson(timestampsPath);
    if (shaderTimestamps.has_value()) {
        if (shaderTimestamps.value()[slangPath.GetStem().CStr()] == Plu::GetFileEditTime(slangPath)) {
            PLU_CORE_INFO("Shader already in cache. Skipping compilation");
            return;
        }
    }

    Slang::ComPtr<slang::IBlob> diagnosticsBlob;
    Slang::ComPtr shaderModule(gSlangSession->loadModuleFromSource(slangPath.GetStem().CStr(), slangPath.CStr(), nullptr, diagnosticsBlob.writeRef()));

    if (diagnosticsBlob) {
        PLU_CORE_ERROR("Shader compilation error: {}", static_cast<const char*>(diagnosticsBlob->getBufferPointer()));
        return;
    }

    slang::ProgramLayout* layout = shaderModule->getLayout();
    slang::TypeReflection* type = layout->findTypeByName("ShaderParams");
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

        PLU_CORE_INFO("Shader Param {}, kind {}, numElements {}", name, static_cast<int>(kind) == 4 ? "Vector" : "Scalar", numElements);
    }

    Slang::ComPtr<ISlangBlob> spirv;
    shaderModule->getTargetCode(0, spirv.writeRef(), diagnosticsBlob.writeRef());

    if (diagnosticsBlob) {
        PLU_CORE_ERROR("Shader compilation error: {}", static_cast<const char*>(diagnosticsBlob->getBufferPointer()));
        return;
    }

    Plu::Path cachePath = timestampsPath.GetParentPath().ToString().ToNarrow();
    cachePath.Append(slangPath.GetStem() + PLU_BINARY_EXT);

    std::filesystem::create_directories(cachePath.GetParentPath().CStr());
    Plu::BinaryFileWriter writer(cachePath);
    writer.Write(spirv->getBufferPointer(), spirv->getBufferSize());
    writer.CloseFile();

    JSON newTimestamps;
    if (shaderTimestamps.has_value()) newTimestamps = shaderTimestamps.value();
    newTimestamps[slangPath.GetStem().CStr()] = Plu::GetFileEditTime(slangPath);
    Plu::DiskManager::SaveJson(timestampsPath.ToString(), newTimestamps);

    PLU_CORE_INFO("Shader Compiled and saved to {}", cachePath.ToNativeString());
}

Plu::ShaderManager::ShaderManager() = default;

Plu::ShaderManager::~ShaderManager() = default;

void Plu::ShaderManager::Init(ApplicationInfo *appInfo)
{
    mAppInfo = appInfo;
}

void Plu::ShaderManager::CompileShader(Path slangShaderPath)
{
    mAppInfo->AppThreadPool->Run([slangShaderPath]() {
        CompileShaderOnWorker(slangShaderPath);
    }, ETaskPrority::BACKGROUND);
}
