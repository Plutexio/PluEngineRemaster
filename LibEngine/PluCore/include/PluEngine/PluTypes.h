//
// Created by Plutex on 11.01.2026.
//

#ifndef PLUENGINE_PLUTYPES_H
#define PLUENGINE_PLUTYPES_H

// Vec2/3/4, IVec2/3/4, UVec2/3/4, Matrix4 and Quaternion (with their DefaultHash) live in PluBase.
#include "PluBase/Types.h"

// Spelled out rather than left to the engine PCH: targets without it (PluRuntime) include this too.
#include <nlohmann/json.hpp>

#include "PluEngine/Core/JsonStrings.h"

typedef nlohmann::json JSON;

#endif //PLUENGINE_PLUTYPES_H
