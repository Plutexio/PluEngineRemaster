//
// Created by Plutex on 11/28/26.
//

#include "PluEngine/Render/Shaders/ShaderManager.h"

Plu::ShaderManager::ShaderManager() = default;

Plu::ShaderManager::~ShaderManager() = default;

void Plu::ShaderManager::Init(ApplicationInfo *appInfo)
{
    mAppInfo = appInfo;

    slang::createGlobalSession(mSlangGlobalSession.writeRef());
    mSlangTargets.PushBack(slang::TargetDesc{
        .format = SLANG_SPIRV,
        .profile = mSlangGlobalSession->findProfile("spirv_1_5")
    });
    mSlangCompilerOptions.PushBack(slang::CompilerOptionEntry{
        slang::CompilerOptionName::EmitSpirvDirectly,
        slang::CompilerOptionValue{
            .kind = slang::CompilerOptionValueKind::Int,
            .intValue0 = 1
        }
    });
    slang::SessionDesc sessionDesc{};
    sessionDesc.targets = mSlangTargets.Data();
    sessionDesc.targetCount = mSlangTargets.Size();
    sessionDesc.defaultMatrixLayoutMode = SLANG_MATRIX_LAYOUT_COLUMN_MAJOR;
    sessionDesc.compilerOptionEntries = mSlangCompilerOptions.Data();
    sessionDesc.compilerOptionEntryCount = mSlangCompilerOptions.Size();

    mSlangGlobalSession->createSession(sessionDesc, mSlangSession.writeRef());
}
