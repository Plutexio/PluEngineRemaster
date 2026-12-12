//
// Created by Plutex on 12/12/26.
//

#ifndef PLUENGINE_VULKANVALIDATIONSETTINGS_H
#define PLUENGINE_VULKANVALIDATIONSETTINGS_H

#include "PluEngine/Core.h"
#include "VulkanValidationSettings.generated.h"

namespace Plu
{
#ifdef PLU_DEBUG
    inline constexpr bool kVulkanValidationEnabledByDefault = true;
#else
    inline constexpr bool kVulkanValidationEnabledByDefault = false;
#endif

    PLU_STRUCT()
    struct PLURENDER_API VulkanValidationSettings
    {
        REFLECTION_BODY_VULKANVALIDATIONSETTINGS()
    public:
        PLU_PROPERTY()
        bool EnableValidation = kVulkanValidationEnabledByDefault;
        PLU_PROPERTY()
        bool SynchronizationValidation = true;
        PLU_PROPERTY()
        bool BestPractices = false;
        PLU_PROPERTY()
        bool BreakOnError = false;

        static PathW GetJSONPath();
        static VulkanValidationSettings Load();
        bool Save() const;
    };
}

#endif //PLUENGINE_VULKANVALIDATIONSETTINGS_H
