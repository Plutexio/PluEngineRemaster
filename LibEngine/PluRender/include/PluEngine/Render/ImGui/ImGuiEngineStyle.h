#ifndef PLUENGINE_IMGUIENGINESTYLE_H
#define PLUENGINE_IMGUIENGINESTYLE_H

#include "PluEngine/Core.h"

struct ImGuiStyle;

namespace Plu
{
    PLURENDER_API void ApplyImGuiEngineStyle(ImGuiStyle& style, float dpiScale);
}

#endif //PLUENGINE_IMGUIENGINESTYLE_H
