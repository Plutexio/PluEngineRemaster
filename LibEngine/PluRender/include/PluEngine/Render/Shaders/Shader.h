//
// Created by Plutex on 11/28/26.
//

#ifndef PLUENGINE_SHADER_H
#define PLUENGINE_SHADER_H

#include "PluSTL/PluSTL_FWD.h"
#include "PluEngine/Core.h"
#include "PluEngine/Core/Objects/EngineObject.h"
#include "Shader.generated.h"

namespace Plu
{
    PLU_CLASS()
    class PLURENDER_API Shader : public EngineObject
    {
        REFLECTION_BODY_SHADER()
    private:
        friend class ShaderManager;

        Path mPathToSlang;
        Path mPathToAPILang;

        void* mBinaryData = nullptr;
        UInt64 mBinaryDataSize = 0;
    public:
        Shader();
        ~Shader() override;

        Path GetPathToPrecompiledCode();
        Path GetPathToSlang();


        void LoadPrecompiledCodeFromDisk();
        [[nodiscard]] void* GetPrecompiledCodePointer() const;
        [[nodiscard]] UInt64 GetPrecompiledCodeSize() const;
        void FreePrecompiledCode();
    };
}

#endif //PLUENGINE_SHADER_H
