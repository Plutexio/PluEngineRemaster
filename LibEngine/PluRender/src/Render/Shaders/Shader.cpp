//
// Created by Plutex on 11/28/26.
//

#include "PluEngine/Render/Shaders/Shader.h"

#include "PluEngine/Core/DiskManager.h"

Plu::Shader::Shader()
{
}

Plu::Shader::~Shader()
{
}

Plu::Path Plu::Shader::GetPathToPrecompiledCode()
{
    return mPathToAPILang;
}

Plu::Path Plu::Shader::GetPathToSlang()
{
    return mPathToSlang;
}

void Plu::Shader::LoadPrecompiledCodeFromDisk()
{
    BinaryFileReader reader(GetPathToPrecompiledCode());
    UInt64 sizeToRead;
    reader.Read(sizeToRead);
    mBinaryData = malloc(sizeToRead);
    if (!mBinaryData) {
        PLU_CORE_ERROR("Failed to allocate memory for Shader Binary!");
        return;
    }
    reader.Read(mBinaryData, sizeToRead);
    mBinaryDataSize = sizeToRead;
}

void * Plu::Shader::GetPrecompiledCodePointer() const
{
    return mBinaryData;
}

UInt64 Plu::Shader::GetPrecompiledCodeSize() const
{
    return mBinaryDataSize;
}

void Plu::Shader::FreePrecompiledCode()
{
    free(mBinaryData);
    mBinaryData = nullptr;
}
