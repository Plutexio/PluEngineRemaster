//
// Created by Plutex on 11/30/26.
//

#include "PluEngine/Vulkan/VulkanShader.h"

#include "PluEngine/Render/Shaders/Shader.h"

Plu::VulkanShader::~VulkanShader()
{
    if (mVkShaderModule && mPluVkContext) {
        vkDestroyShaderModule(mPluVkContext->LogicalDevice, mVkShaderModule, nullptr);
    }
}

bool Plu::VulkanShader::CreateShader(TUsePointer<Shader> shader, void *apiContextPtr)
{
    if (!shader->GetPrecompiledCodePointer()) {
        PLU_CORE_ERROR("Shader precompiled code isn't loaded yet, load before creating an APIShader!");
        return false;
    }
    VkShaderModuleCreateInfo shaderModuleCreateInfo{};
    shaderModuleCreateInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    shaderModuleCreateInfo.codeSize = shader->GetPrecompiledCodeSize();
    shaderModuleCreateInfo.pCode = static_cast<UInt32*>(shader->GetPrecompiledCodePointer());

    PluVkContext* ctx = static_cast<PluVkContext*>(apiContextPtr);
    mPluVkContext = ctx;
    if (!ctx->LogicalDevice) {
        PLU_CORE_ERROR("No logical device created yet! Aborting VulkanShader creation!");
        return false;
    }

    VkResult res = vkCreateShaderModule(ctx->LogicalDevice, &shaderModuleCreateInfo, nullptr, &mVkShaderModule);
    if (res != VK_SUCCESS) {
        throw std::runtime_error("Shader Module Creation");
    }
    return true;
}

VkShaderModule* Plu::VulkanShader::GetVulkanShader()
{
    return &mVkShaderModule;
}
