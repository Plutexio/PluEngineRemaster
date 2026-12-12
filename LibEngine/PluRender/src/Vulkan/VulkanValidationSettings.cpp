//
// Created by Plutex on 12/12/26.
//

#include "PluEngine/Vulkan/VulkanValidationSettings.h"

#include "PluEngine/PluUtils.h"
#include "PluEngine/Core/DiskManager.h"
#include "PluEngine/Core/Reflection/TypeTraits.h"

Plu::PathW Plu::VulkanValidationSettings::GetJSONPath()
{
    return GetExePath().GetParentPath() / L"VulkanValidationSettings.json";
}

Plu::VulkanValidationSettings Plu::VulkanValidationSettings::Load()
{
    PLU_PROFILE_SCOPE("VulkanValidationSettings::Load");

    VulkanValidationSettings settings;
    std::optional<nlohmann::json> json = DiskManager::LoadJson(GetJSONPath());
    if (!json.has_value()) {
        if (settings.Save()) {
            PLU_CORE_INFO("VkAPI Wrote default VulkanValidationSettings.json next to the executable");
        }
        return settings;
    }

    DeserializationContext dc;
    TypeSerializer<TypeInfo*>::Deserialize(&dc, json.value(), GetStaticClass(), &settings);
    return settings;
}

bool Plu::VulkanValidationSettings::Save() const
{
    const nlohmann::json json = GetStaticClass()->SerializeToJSON(const_cast<VulkanValidationSettings*>(this));
    return DiskManager::SaveJson(GetJSONPath().ToString(), json);
}
