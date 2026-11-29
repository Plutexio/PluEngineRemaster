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
    public:
        Shader();
        ~Shader() override;
    };
}

#endif //PLUENGINE_SHADER_H
