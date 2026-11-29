//
// Created by Plutex on 11/28/26.
//

#ifndef PLUENGINE_SHADERMANAGER_H
#define PLUENGINE_SHADERMANAGER_H

#include <shader-slang/slang.h>
#include <shader-slang/slang-com-ptr.h>

#include "PluEngine/Core.h"
#include "PluEngine/Core/Objects/EngineObject.h"
#include "PluSTL/PluSTL_FWD.h"
#include "ShaderManager.generated.h"

namespace Plu
{
    PLU_CLASS()
    class PLURENDER_API ShaderManager : public EngineObject
    {
        REFLECTION_BODY_SHADERMANAGER()
    private:
        ApplicationInfo* mAppInfo = nullptr;
    public:
        ShaderManager();
        ~ShaderManager() override;

        void Init(ApplicationInfo* appInfo);

        //No thread lock, can call from every thread
        void CompileShader(Path slangShaderPath);
    };
}

#endif //PLUENGINE_SHADERMANAGER_H
