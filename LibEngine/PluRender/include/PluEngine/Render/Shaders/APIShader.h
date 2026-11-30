//
// Created by Plutex on 11/30/26.
//

#ifndef PLUENGINE_APISHADER_H
#define PLUENGINE_APISHADER_H
#include "PluEngine/Core/Objects/EngineObject.h"
#include "APIShader.generated.h"

namespace Plu
{
    class Shader;
    PLU_CLASS(Abstract)
    class PLURENDER_API APIShader : public EngineObject
    {
        REFLECTION_BODY_APISHADER()
    public:
        virtual bool CreateShader(TUsePointer<Shader> shader, void *apiContextPtr) = 0;
    };
}

#endif //PLUENGINE_APISHADER_H
