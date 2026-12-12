//
// Created by Plutex on 11/25/26.
//

#define VMA_IMPLEMENTATION
#include "PluEngine/Vulkan/VulkanGraphicsController.h"

#include "PluBase/ThreadAffinity.h"
#include "PluEngine/Vulkan/Images/TextureView.h"
#include "PluEngine/Core/ApplicationInfo.h"
#include "PluEngine/Platform/Platform.h"
#include "PluEngine/Platform/Window.h"
#include "PluBase/Types.h"
#include "PluEngine/Core/Objects/EngineObjectManager.h"
#include "PluEngine/Gameplay/Scenes/SceneManager.h"
#include "PluEngine/Platform/WindowsManager.h"
#include "PluEngine/Render/RenderTarget.h"
#include "PluEngine/Render/SceneRenderer.h"
#include "PluEngine/Render/Shaders/Shader.h"
#include "PluEngine/Render/Shaders/ShaderManager.h"
#include "PluEngine/ThreadPool/ThreadPool.h"
#include "PluEngine/Vulkan/VkUtils.h"
#include "PluEngine/Vulkan/Buffers/VertexBuffer.h"
#include "PluSTL/Pointers/ThreadObjectCreation.h"
#include "PluEngine/Vulkan/VulkanShader.h"
#include "PluEngine/Vulkan/Buffers/IndexBuffer.h"
#include "PluEngine/Vulkan/Buffers/VertexBuffer.h"
#include "PluEngine/Vulkan/ImGui/VulkanImGuiRendererBackend.h"
#include "PluEngine/Vulkan/Utils/SingleTimCommands.h"

#include <cstring>

#include "PluEngine/Vulkan/Utils/ImageUtils.h"


namespace
{
    constexpr const char* kVulkanValidationLayerName = "VK_LAYER_KHRONOS_validation";

    bool IsVulkanInstanceLayerAvailable(const char* layerName)
    {
        UInt32 layerCount = 0;
        vkEnumerateInstanceLayerProperties(&layerCount, nullptr);
        DynamicArray<VkLayerProperties> layers;
        layers.Resize(layerCount);
        vkEnumerateInstanceLayerProperties(&layerCount, layers.Data());
        for (const VkLayerProperties& layer : layers) {
            if (std::strcmp(layer.layerName, layerName) == 0) return true;
        }
        return false;
    }

    bool IsVulkanInstanceExtensionAvailable(const char* extensionName, const char* providingLayer = nullptr)
    {
        UInt32 extensionCount = 0;
        vkEnumerateInstanceExtensionProperties(providingLayer, &extensionCount, nullptr);
        DynamicArray<VkExtensionProperties> extensions;
        extensions.Resize(extensionCount);
        vkEnumerateInstanceExtensionProperties(providingLayer, &extensionCount, extensions.Data());
        for (const VkExtensionProperties& extension : extensions) {
            if (std::strcmp(extension.extensionName, extensionName) == 0) return true;
        }
        return false;
    }

    const char* VulkanDebugMessageTypeName(VkDebugUtilsMessageTypeFlagsEXT types)
    {
        if (types & VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT) return "Validation";
        if (types & VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT) return "Performance";
        if (types & VK_DEBUG_UTILS_MESSAGE_TYPE_DEVICE_ADDRESS_BINDING_BIT_EXT) return "DeviceAddressBinding";
        return "General";
    }

    VKAPI_ATTR VkBool32 VKAPI_CALL VulkanDebugCallback(
        VkDebugUtilsMessageSeverityFlagBitsEXT severity,
        VkDebugUtilsMessageTypeFlagsEXT types,
        const VkDebugUtilsMessengerCallbackDataEXT* callbackData,
        void* userData)
    {
        const char* typeName = VulkanDebugMessageTypeName(types);
        const char* messageId = callbackData->pMessageIdName ? callbackData->pMessageIdName : "-";
        const char* message = callbackData->pMessage ? callbackData->pMessage : "";

        if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) {
            PLU_CORE_ERROR("VkDebug [{}] {}: {}", typeName, messageId, message);
            const auto* settings = static_cast<const Plu::VulkanValidationSettings*>(userData);
            if (settings && settings->BreakOnError) {
                PLU_DEBUGBREAK();
            }
        } else if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT) {
            PLU_CORE_WARN("VkDebug [{}] {}: {}", typeName, messageId, message);
        } else {
            PLU_CORE_TRACE("VkDebug [{}] {}: {}", typeName, messageId, message);
        }
        return VK_FALSE;
    }

    VkDebugUtilsMessengerCreateInfoEXT MakeVulkanDebugMessengerCreateInfo(const Plu::VulkanValidationSettings* settings)
    {
        VkDebugUtilsMessengerCreateInfoEXT createInfo = {};
        createInfo.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
        createInfo.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT
            | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
        createInfo.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT
            | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT
            | VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
        createInfo.pfnUserCallback = VulkanDebugCallback;
        createInfo.pUserData = const_cast<Plu::VulkanValidationSettings*>(settings);
        return createInfo;
    }
}

void Plu::VulkanGraphicsController::CreateInstance()
{
    PLU_PROFILE_SCOPE("VkAPI::CreateInstance");

    VkApplicationInfo appInfo = {};
    appInfo.pApplicationName = "Vulkan Test";
    appInfo.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
    appInfo.apiVersion = VK_API_VERSION_1_3;
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;

    mValidationSettings = VulkanValidationSettings::Load();

    DynamicArray<const char*> extensions = mAppInfo->AppPlatform->GetRequiredVulkanInstanceExtensions();
    DynamicArray<const char*> layers;

    bool enableValidation = false;
    if (mValidationSettings.EnableValidation) {
        enableValidation = IsVulkanInstanceLayerAvailable(kVulkanValidationLayerName);
        if (enableValidation) {
            layers.PushBack(kVulkanValidationLayerName);
        } else {
            PLU_CORE_WARN("VkAPI {} is not installed, Vulkan validation is disabled", kVulkanValidationLayerName);
        }
    }

    const bool enableDebugUtils = enableValidation
        && (IsVulkanInstanceExtensionAvailable(VK_EXT_DEBUG_UTILS_EXTENSION_NAME)
            || IsVulkanInstanceExtensionAvailable(VK_EXT_DEBUG_UTILS_EXTENSION_NAME, kVulkanValidationLayerName));
    if (enableDebugUtils) {
        extensions.PushBack(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    }

    DynamicArray<VkValidationFeatureEnableEXT> enabledValidationFeatures;
    if (enableValidation) {
        if (mValidationSettings.SynchronizationValidation) {
            enabledValidationFeatures.PushBack(VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT);
        }
        if (mValidationSettings.BestPractices) {
            enabledValidationFeatures.PushBack(VK_VALIDATION_FEATURE_ENABLE_BEST_PRACTICES_EXT);
        }
    }

    bool enableValidationFeatures = false;
    if (!enabledValidationFeatures.IsEmpty()) {
        enableValidationFeatures = IsVulkanInstanceExtensionAvailable(VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME, kVulkanValidationLayerName);
        if (enableValidationFeatures) {
            extensions.PushBack(VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME);
        } else {
            PLU_CORE_WARN("VkAPI {} is not available, synchronization and best practices validation are disabled",
                VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME);
        }
    }

    VkDebugUtilsMessengerCreateInfoEXT debugMessengerCreateInfo = MakeVulkanDebugMessengerCreateInfo(&mValidationSettings);

    VkValidationFeaturesEXT validationFeatures = {};
    validationFeatures.sType = VK_STRUCTURE_TYPE_VALIDATION_FEATURES_EXT;
    validationFeatures.enabledValidationFeatureCount = static_cast<UInt32>(enabledValidationFeatures.Size());
    validationFeatures.pEnabledValidationFeatures = enabledValidationFeatures.Data();

    const void* instancePNext = nullptr;
    if (enableDebugUtils) {
        debugMessengerCreateInfo.pNext = instancePNext;
        instancePNext = &debugMessengerCreateInfo;
    }
    if (enableValidationFeatures) {
        validationFeatures.pNext = instancePNext;
        instancePNext = &validationFeatures;
    }

    VkInstanceCreateInfo createInfo = {};
    createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    createInfo.pNext = instancePNext;
    createInfo.pApplicationInfo = &appInfo;
    createInfo.enabledExtensionCount = static_cast<UInt32>(extensions.Size());
    createInfo.ppEnabledExtensionNames = extensions.Data();
    createInfo.enabledLayerCount = static_cast<UInt32>(layers.Size());
    createInfo.ppEnabledLayerNames = layers.Data();

    VkResult res = vkCreateInstance(&createInfo, nullptr, &mPluVkContext.Instance);
    if (res != VK_SUCCESS) {
        PLU_CORE_ERROR("VkAPI vkCreateInstance failed with VkResult {}", static_cast<Int32>(res));
        throw std::runtime_error("Vk Instance Creation");
    }

    if (enableValidation) {
        PLU_CORE_INFO("VkAPI Vulkan validation enabled (synchronization: {}, best practices: {})",
            enableValidationFeatures && mValidationSettings.SynchronizationValidation,
            enableValidationFeatures && mValidationSettings.BestPractices);
    }

    if (enableDebugUtils) {
        debugMessengerCreateInfo.pNext = nullptr;
        CreateDebugMessenger(debugMessengerCreateInfo);
    }
}

void Plu::VulkanGraphicsController::CreateDebugMessenger(const VkDebugUtilsMessengerCreateInfoEXT& createInfo)
{
    const auto createMessenger = reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(
        vkGetInstanceProcAddr(mPluVkContext.Instance, "vkCreateDebugUtilsMessengerEXT"));
    if (!createMessenger) {
        PLU_CORE_WARN("VkAPI vkCreateDebugUtilsMessengerEXT is not available, Vulkan debug messages are not logged");
        return;
    }

    const VkResult res = createMessenger(mPluVkContext.Instance, &createInfo, nullptr, &mPluVkContext.DebugMessenger);
    if (res != VK_SUCCESS) {
        PLU_CORE_WARN("VkAPI vkCreateDebugUtilsMessengerEXT failed with VkResult {}", static_cast<Int32>(res));
        mPluVkContext.DebugMessenger = VK_NULL_HANDLE;
        return;
    }
}

void Plu::VulkanGraphicsController::DestroyDebugMessenger()
{
    if (mPluVkContext.DebugMessenger == VK_NULL_HANDLE) return;

    const auto destroyMessenger = reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(
        vkGetInstanceProcAddr(mPluVkContext.Instance, "vkDestroyDebugUtilsMessengerEXT"));
    if (destroyMessenger) {
        destroyMessenger(mPluVkContext.Instance, mPluVkContext.DebugMessenger, nullptr);
    }
    mPluVkContext.DebugMessenger = VK_NULL_HANDLE;
}

void Plu::VulkanGraphicsController::ChoosePhysicalDevice(PhysicalDevicePreference preference) {

    UInt32 physicalDeviceCount = 0;
    VkResult res = VK_NOT_READY;
    res = vkEnumeratePhysicalDevices(mPluVkContext.Instance, &physicalDeviceCount, nullptr);
    if (res != VK_SUCCESS) {
        throw std::runtime_error("Getting Number of physical devices");
    }
    DynamicArray<VkPhysicalDevice> physicalDevices;
    physicalDevices.Resize(physicalDeviceCount);
    res = vkEnumeratePhysicalDevices(mPluVkContext.Instance, &physicalDeviceCount, physicalDevices.Data());
    if (res != VK_SUCCESS) {
        throw std::runtime_error("Getting physical devices");
    }

    Int32 chosenPhysicalDeviceIndex = -1;
    if (preference == PhysicalDevicePreference::DontCare) {
        goto finished;
    }
    for (UInt32 i = 0; i < physicalDeviceCount; i++) {
        VkPhysicalDeviceProperties2 deviceProperties{};
        deviceProperties.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
        vkGetPhysicalDeviceProperties2(physicalDevices[i], &deviceProperties);
        switch (preference) {
            case PhysicalDevicePreference::DontCare:
                break;
            case PhysicalDevicePreference::Discrete:
                if (deviceProperties.properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) {
                    chosenPhysicalDeviceIndex = static_cast<Int32>(i);
                    goto finished;
                }
                break;
            case PhysicalDevicePreference::Integrated:
                if (deviceProperties.properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) {
                    chosenPhysicalDeviceIndex = static_cast<Int32>(i);
                    goto finished;
                }
                break;
        }
    }
    finished:
    if (chosenPhysicalDeviceIndex == -1) {
        chosenPhysicalDeviceIndex = 0;
    }

    VkPhysicalDeviceProperties2 deviceProperties{};
    deviceProperties.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
    vkGetPhysicalDeviceProperties2(physicalDevices[chosenPhysicalDeviceIndex], &deviceProperties);
    mPluVkContext.PhysicalDeviceProperties = deviceProperties.properties;
    mPluVkContext.PhysicalDevice = physicalDevices[chosenPhysicalDeviceIndex];
    PLU_CORE_INFO("Selected GPU: {}", mPluVkContext.PhysicalDeviceProperties.deviceName);
}

void Plu::VulkanGraphicsController::CreateLogicalDeviceAndQueues() {
    UInt32 queueFamilyCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(mPluVkContext.PhysicalDevice, &queueFamilyCount, nullptr);
    DynamicArray<VkQueueFamilyProperties> queueFamilies;
    queueFamilies.Resize(queueFamilyCount);
    vkGetPhysicalDeviceQueueFamilyProperties(mPluVkContext.PhysicalDevice, &queueFamilyCount, queueFamilies.Data());

    UInt32 graphicsQueueIdx = -1;
    for (UInt32 i = 0; i < queueFamilies.Size(); ++i) {
        if (queueFamilies[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) {
            graphicsQueueIdx = i;
            break;
        }
    }

    if (!mAppInfo->AppPlatform->GetVulkanPresentationSupport(mPluVkContext.Instance,
        mPluVkContext.PhysicalDevice, graphicsQueueIdx)) {
        throw std::runtime_error("Presentation Settings");
        }

    float queuePriority = 1.0f;
    VkDeviceQueueCreateInfo queueCreateInfo = {};
    queueCreateInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    queueCreateInfo.queueFamilyIndex = graphicsQueueIdx;
    queueCreateInfo.queueCount = 1;
    queueCreateInfo.pQueuePriorities = &queuePriority;

    mPluVkContext.GraphicsQueueIdx = graphicsQueueIdx;

    DynamicArray<const char*> deviceExtensions = {
        VK_KHR_SWAPCHAIN_EXTENSION_NAME
    };

    VkPhysicalDeviceVulkan12Features enabledVk12Features = {};
    enabledVk12Features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES,
    enabledVk12Features.descriptorIndexing = true;
    enabledVk12Features.shaderSampledImageArrayNonUniformIndexing = true;
    enabledVk12Features.descriptorBindingVariableDescriptorCount = true;
    enabledVk12Features.runtimeDescriptorArray = true;
    enabledVk12Features.bufferDeviceAddress = true;

    VkPhysicalDeviceVulkan13Features enabledVk13Features = {};
    enabledVk13Features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
    enabledVk13Features.pNext = &enabledVk12Features;
    enabledVk13Features.synchronization2 = true;
    enabledVk13Features.dynamicRendering = true;

    VkPhysicalDeviceFeatures enabledVkFeatures = {};
    enabledVkFeatures.samplerAnisotropy = true;
    enabledVkFeatures.shaderInt64 = VK_TRUE;

    VkDeviceCreateInfo deviceCreateInfo = {};
    deviceCreateInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    deviceCreateInfo.pNext = &enabledVk13Features;
    deviceCreateInfo.queueCreateInfoCount = 1;
    deviceCreateInfo.pQueueCreateInfos = &queueCreateInfo;
    deviceCreateInfo.enabledExtensionCount = static_cast<UInt32>(deviceExtensions.Size());
    deviceCreateInfo.ppEnabledExtensionNames = deviceExtensions.Data();
    deviceCreateInfo.pEnabledFeatures = &enabledVkFeatures;

    VkResult res = VK_NOT_READY;
    res = vkCreateDevice(
        mPluVkContext.PhysicalDevice,
        &deviceCreateInfo,
        nullptr,
        &mPluVkContext.LogicalDevice
    );
    if (res != VK_SUCCESS) {
        throw std::runtime_error("Logical Device Creation");
    }
    vkGetDeviceQueue(mPluVkContext.LogicalDevice, graphicsQueueIdx, 0, &mPluVkContext.GraphicsQueue);

}

void Plu::VulkanGraphicsController::CreateAllocator()
{
    VmaVulkanFunctions vkFuncs = {};
    vkFuncs.vkGetInstanceProcAddr = vkGetInstanceProcAddr;
    vkFuncs.vkGetDeviceProcAddr = vkGetDeviceProcAddr;

    VmaAllocatorCreateInfo allocatorCreateInfo = {};
    allocatorCreateInfo.flags = VMA_ALLOCATOR_CREATE_BUFFER_DEVICE_ADDRESS_BIT;
    allocatorCreateInfo.vulkanApiVersion = VK_API_VERSION_1_3;
    allocatorCreateInfo.instance = mPluVkContext.Instance;
    allocatorCreateInfo.physicalDevice = mPluVkContext.PhysicalDevice;
    allocatorCreateInfo.device = mPluVkContext.LogicalDevice;
    allocatorCreateInfo.pVulkanFunctions = &vkFuncs;

    VkResult res = VK_NOT_READY;
    res = vmaCreateAllocator(&allocatorCreateInfo, &mPluVkContext.Allocator);

    if (res != VK_SUCCESS) {
        throw std::runtime_error("Vma Allocator Creation");
    }
}

void Plu::VulkanGraphicsController::CreateSurface(TUsePointer<IWindow> window)
{
    if (!mAppInfo->AppPlatform->CreateVulkanSurface(window, mPluVkContext.Instance, &mPluVkContext.WindowContexts[window->GetWindowID()].Surface)) {
        throw std::runtime_error("Surface Creation");
    }
}

void Plu::VulkanGraphicsController::CreateSwapchain(TUsePointer<IWindow> window)
{
    VkSurfaceCapabilitiesKHR surfaceCapabilities = {};
    VkResult res = VK_NOT_READY;
    res = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(mPluVkContext.PhysicalDevice, mPluVkContext.WindowContexts[window->GetWindowID()].Surface, &surfaceCapabilities);
    if (res != VK_SUCCESS) {
        throw std::runtime_error("Surface Capabilities");
    }

    VkExtent2D swapchainExtent = surfaceCapabilities.currentExtent;
    if (swapchainExtent.width == 0xFFFFFFFF) {
        swapchainExtent.width = window->GetWidth();
        swapchainExtent.height = window->GetHeight();
    }
    mPluVkContext.WindowContexts[window->GetWindowID()].Extent = swapchainExtent;
    VkSwapchainCreateInfoKHR swapchainCreateInfo = {};
    swapchainCreateInfo.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    swapchainCreateInfo.surface = mPluVkContext.WindowContexts[window->GetWindowID()].Surface;
    swapchainCreateInfo.minImageCount = surfaceCapabilities.minImageCount;
    swapchainCreateInfo.imageFormat = SwapchainImageFormat;
    swapchainCreateInfo.imageColorSpace = VK_COLORSPACE_SRGB_NONLINEAR_KHR;
    swapchainCreateInfo.imageExtent = swapchainExtent;
    swapchainCreateInfo.imageArrayLayers = 1;
    swapchainCreateInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    swapchainCreateInfo.preTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
    swapchainCreateInfo.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    swapchainCreateInfo.presentMode = VK_PRESENT_MODE_FIFO_KHR;

    res = vkCreateSwapchainKHR(mPluVkContext.LogicalDevice, &swapchainCreateInfo, nullptr, &mPluVkContext.WindowContexts[window->GetWindowID()].Swapchain);
    if (res != VK_SUCCESS) {
        throw std::runtime_error("Swapchain Creation");
    }
}

void Plu::VulkanGraphicsController::CreateSwapchainImageViews(TUsePointer<IWindow> window)
{
    UInt32 imageCount = 0;
    VkResult res = VK_NOT_READY;
    res = vkGetSwapchainImagesKHR(mPluVkContext.LogicalDevice, mPluVkContext.WindowContexts[window->GetWindowID()].Swapchain, &imageCount, nullptr);
    if (res != VK_SUCCESS) {
        throw std::runtime_error("Swapchain Images Number");
    }
    DynamicArray<VkImage> swapchainImages;
    swapchainImages.Resize(imageCount);
    res = vkGetSwapchainImagesKHR(mPluVkContext.LogicalDevice, mPluVkContext.WindowContexts[window->GetWindowID()].Swapchain, &imageCount, swapchainImages.Data());
    if (res != VK_SUCCESS) {
        throw std::runtime_error("Swapchain Images Gathering");
    }
    mPluVkContext.WindowContexts[window->GetWindowID()].Views.Resize(imageCount);
    mPluVkContext.WindowContexts[window->GetWindowID()].Images = swapchainImages;

    ThreadObjectCreationContext ctx(GetMainThreadId());
    ThreadCreationLock lock(ctx);

    for (UInt32 i = 0; i < imageCount; i++) {
        mPluVkContext.WindowContexts[window->GetWindowID()].Views[i] = mAppInfo->AppObjectManager->CreateObjectForThread<TextureView>(lock,swapchainImages[i], SwapchainImageFormat, &mPluVkContext);
    }
}

void Plu::VulkanGraphicsController::CreateSemaphores(TUsePointer<IWindow> window)
{
    VkSemaphoreCreateInfo semaphoreCreateInfo{};
    semaphoreCreateInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    VkResult res = VK_NOT_READY;
    for (UInt32 i = 0; i < FramesInFlight; i++) {
        res = vkCreateSemaphore(mPluVkContext.LogicalDevice, &semaphoreCreateInfo, nullptr, &mPluVkContext.WindowContexts[window->GetWindowID()].ImageAvailableSemaphores[i]);
        if (res != VK_SUCCESS) {
            throw std::runtime_error("Semaphores Creation");
        }
    }
    mPluVkContext.WindowContexts[window->GetWindowID()].RenderFinishedSemaphores.Resize(mPluVkContext.WindowContexts[window->GetWindowID()].Views.Size());
    for (UInt32 i = 0; i < mPluVkContext.WindowContexts[window->GetWindowID()].Views.Size(); i++) {
        res = vkCreateSemaphore(mPluVkContext.LogicalDevice, &semaphoreCreateInfo, nullptr, &mPluVkContext.WindowContexts[window->GetWindowID()].RenderFinishedSemaphores[i]);
        if (res != VK_SUCCESS) {
            throw std::runtime_error("Semaphores Creation");
        }
    }
}

void Plu::VulkanGraphicsController::CreatePipelineLayout()
{
    VkPushConstantRange pushConstantRange{};
    pushConstantRange.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    pushConstantRange.size = sizeof(PushConstants);

    VkPipelineLayoutCreateInfo pipelineLayoutCreateInfo{};
    pipelineLayoutCreateInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pipelineLayoutCreateInfo.pushConstantRangeCount = 1;
    pipelineLayoutCreateInfo.pPushConstantRanges = &pushConstantRange;
    pipelineLayoutCreateInfo.setLayoutCount = 1;
    pipelineLayoutCreateInfo.pSetLayouts = &mDescriptorSetLayout;

    VkResult res = VK_NOT_READY;
    res = vkCreatePipelineLayout(mPluVkContext.LogicalDevice, &pipelineLayoutCreateInfo, nullptr, &mPluVkContext.PipelineLayout);
    if (res != VK_SUCCESS) {
        throw std::runtime_error("PipelineLayout creation");
    }
}

void Plu::VulkanGraphicsController::CreatePipeline(bool lockMutex)
{
    TOwningPointer<std::lock_guard<std::mutex>> guard = nullptr;
    if (lockMutex) {
        guard = CreateOwning<std::lock_guard<std::mutex>>(mPipelineShaderMutex);
    }

    ConcurrentArray<TUsePointer<Shader>>* shaders = mAppInfo->AppShaderManager->GetAllShaders();
    shaders->ForEach([this](auto, const auto& shader) {
        LoadShaderInternal(shader, false);
    });

    DynamicArray<VkPipelineShaderStageCreateInfo> shaderStages;
    mShaders.ForEach([&shaderStages](auto idx, const auto& shader) {
        shaderStages.PushBack({
            .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
            .stage = VK_SHADER_STAGE_VERTEX_BIT,
            .module = *shader->GetVulkanShader(), .pName = "main"
        });
        shaderStages.PushBack({
            .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
            .stage = VK_SHADER_STAGE_FRAGMENT_BIT,
            .module = *shader->GetVulkanShader(), .pName = "main"
        });
    });

    const bool hasShadersToLink = !shaderStages.IsEmpty();
    if (!hasShadersToLink) return;

    DynamicArray<VkDynamicState> dynamicStates = {
        VK_DYNAMIC_STATE_VIEWPORT,
        VK_DYNAMIC_STATE_SCISSOR
    };
    VkPipelineDynamicStateCreateInfo dynamicStateCreateInfo{};
    dynamicStateCreateInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamicStateCreateInfo.dynamicStateCount = dynamicStates.Size();
    dynamicStateCreateInfo.pDynamicStates = dynamicStates.Data();

    auto bindingDescription = GetBindingDescriptionForVertex();
    auto attributeDescriptions = GetAttributeDescriptionsForVertex();

    VkPipelineVertexInputStateCreateInfo vertexInputStateCreateInfo{};
    vertexInputStateCreateInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertexInputStateCreateInfo.vertexBindingDescriptionCount = 1;
    vertexInputStateCreateInfo.pVertexBindingDescriptions = &bindingDescription;
    vertexInputStateCreateInfo.vertexAttributeDescriptionCount = static_cast<UInt32>(attributeDescriptions.Size());
    vertexInputStateCreateInfo.pVertexAttributeDescriptions = attributeDescriptions.Data();

    VkPipelineInputAssemblyStateCreateInfo inputAssemblyCreateInfo{};
    inputAssemblyCreateInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    inputAssemblyCreateInfo.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    inputAssemblyCreateInfo.primitiveRestartEnable = VK_FALSE;

    VkPipelineViewportStateCreateInfo viewportStateCreateInfo{};
    viewportStateCreateInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewportStateCreateInfo.viewportCount = 1;
    viewportStateCreateInfo.scissorCount = 1;

    VkPipelineRasterizationStateCreateInfo rasterizationStateCreateInfo{};
    rasterizationStateCreateInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rasterizationStateCreateInfo.depthClampEnable = VK_FALSE;
    rasterizationStateCreateInfo.rasterizerDiscardEnable = VK_FALSE;
    rasterizationStateCreateInfo.polygonMode = VK_POLYGON_MODE_FILL;
    rasterizationStateCreateInfo.cullMode = VK_CULL_MODE_NONE; //TODO
    rasterizationStateCreateInfo.frontFace = VK_FRONT_FACE_CLOCKWISE;
    rasterizationStateCreateInfo.depthBiasEnable = VK_FALSE;
    rasterizationStateCreateInfo.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo multisampleStateCreateInfo{};
    multisampleStateCreateInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisampleStateCreateInfo.sampleShadingEnable = VK_FALSE;
    multisampleStateCreateInfo.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineColorBlendAttachmentState colorBlendAttachmentState{};
    colorBlendAttachmentState.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    colorBlendAttachmentState.blendEnable = VK_FALSE;

    VkPipelineColorBlendStateCreateInfo colorBlendingCreateInfo{};
    colorBlendingCreateInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    colorBlendingCreateInfo.logicOpEnable = VK_FALSE;
    colorBlendingCreateInfo.attachmentCount = 1;
    colorBlendingCreateInfo.pAttachments = &colorBlendAttachmentState;

    VkPipelineRenderingCreateInfo renderingCreateInfo{};
    renderingCreateInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
    renderingCreateInfo.colorAttachmentCount = 1;
    renderingCreateInfo.pColorAttachmentFormats = &SwapchainImageFormat;

    VkGraphicsPipelineCreateInfo pipelineCreateInfo{};
    pipelineCreateInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipelineCreateInfo.stageCount = shaderStages.Size();
    pipelineCreateInfo.pStages = shaderStages.Data();

    pipelineCreateInfo.pVertexInputState = &vertexInputStateCreateInfo;
    pipelineCreateInfo.pInputAssemblyState = &inputAssemblyCreateInfo;
    pipelineCreateInfo.pViewportState = &viewportStateCreateInfo;
    pipelineCreateInfo.pRasterizationState = &rasterizationStateCreateInfo;
    pipelineCreateInfo.pMultisampleState = &multisampleStateCreateInfo;
    pipelineCreateInfo.pColorBlendState = &colorBlendingCreateInfo;
    pipelineCreateInfo.pDynamicState = &dynamicStateCreateInfo;
    pipelineCreateInfo.layout = mPluVkContext.PipelineLayout;

    pipelineCreateInfo.pNext = &renderingCreateInfo;
    pipelineCreateInfo.renderPass = VK_NULL_HANDLE;


    VkResult res = VK_NOT_READY;
    res = vkCreateGraphicsPipelines(mPluVkContext.LogicalDevice, VK_NULL_HANDLE, 1, &pipelineCreateInfo, nullptr, &mPluVkContext.GraphicsPipeline);
    if (res != VK_SUCCESS) {
        throw std::runtime_error("GraphicsPipeline creation");
    }
}

void Plu::VulkanGraphicsController::CreateDescriptorPool()
{
    VkDescriptorPoolSize poolSize{};
    poolSize.type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    poolSize.descriptorCount = MaxTextures;

    VkDescriptorPoolCreateInfo poolCreateInfo{};
    poolCreateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolCreateInfo.maxSets = 1;
    poolCreateInfo.poolSizeCount = 1;
    poolCreateInfo.pPoolSizes = &poolSize;
    vkCreateDescriptorPool(mPluVkContext.LogicalDevice, &poolCreateInfo, nullptr, &mPluVkContext.DescriptorPool);
}

void Plu::VulkanGraphicsController::CreateDescriptorSetLayout()
{
    VkDescriptorBindingFlags bindingFlags = VK_DESCRIPTOR_BINDING_VARIABLE_DESCRIPTOR_COUNT_BIT;

    VkDescriptorSetLayoutBindingFlagsCreateInfo flagsInfo{};
    flagsInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO;
    flagsInfo.bindingCount = 1;
    flagsInfo.pBindingFlags = &bindingFlags;

    VkDescriptorSetLayoutBinding binding{};
    binding.binding = 0;
    binding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    binding.descriptorCount = MaxTextures;
    binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_VERTEX_BIT;

    VkDescriptorSetLayoutCreateInfo layoutCreateInfo{};
    layoutCreateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layoutCreateInfo.pNext = &flagsInfo;
    layoutCreateInfo.bindingCount = 1;
    layoutCreateInfo.pBindings = &binding;
    vkCreateDescriptorSetLayout(mPluVkContext.LogicalDevice, &layoutCreateInfo, nullptr, &mDescriptorSetLayout);
}

void Plu::VulkanGraphicsController::AllocateDescriptorSet()
{
    UInt32 counts[] = {MaxTextures};

    VkDescriptorSetVariableDescriptorCountAllocateInfo varCount{};
    varCount.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_VARIABLE_DESCRIPTOR_COUNT_ALLOCATE_INFO;
    varCount.descriptorSetCount = 1;
    varCount.pDescriptorCounts = counts;

    VkDescriptorSetAllocateInfo descriptorSetAllocateInfo{};
    descriptorSetAllocateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    descriptorSetAllocateInfo.pNext = &varCount;
    descriptorSetAllocateInfo.descriptorPool = mPluVkContext.DescriptorPool;
    descriptorSetAllocateInfo.descriptorSetCount = 1;
    descriptorSetAllocateInfo.pSetLayouts = &mDescriptorSetLayout;
    vkAllocateDescriptorSets(mPluVkContext.LogicalDevice, &descriptorSetAllocateInfo, &mDescriptorSet);
}

void Plu::VulkanGraphicsController::PrepareShaderData()
{
    ThreadObjectCreationContext context(GetMainThreadId());
    ThreadCreationLock lock(context);
    for (int i = 0; i < FramesInFlight; i++) {
        mFrameData[i] = CreateOwningForThread<PushConstantsBuffer<ShaderFrameData>>(lock,
            &mPluVkContext
        );
        ShaderFrameData data{};
        mFrameData[i]->CopyToBuffer(&data);
    }
}

void Plu::VulkanGraphicsController::CreateCommandPool()
{
    VkCommandPoolCreateInfo commandPoolCreateInfo{};
    commandPoolCreateInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    commandPoolCreateInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    commandPoolCreateInfo.queueFamilyIndex = mPluVkContext.GraphicsQueueIdx;

    VkResult res = vkCreateCommandPool(mPluVkContext.LogicalDevice, &commandPoolCreateInfo, nullptr, &mPluVkContext.CommandPool);
    if (res != VK_SUCCESS) {
        throw std::runtime_error("CommandPool creation");
    }
}

void Plu::VulkanGraphicsController::AllocateCommandBuffers()
{
    VkCommandBufferAllocateInfo commandBufferAllocateInfo{};
    commandBufferAllocateInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    commandBufferAllocateInfo.commandPool = mPluVkContext.CommandPool;
    commandBufferAllocateInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    commandBufferAllocateInfo.commandBufferCount = FramesInFlight;

    VkResult res = vkAllocateCommandBuffers(mPluVkContext.LogicalDevice, &commandBufferAllocateInfo, mCommandBuffers.Data());
    if (res != VK_SUCCESS) {
        throw std::runtime_error("CommandBuffer Allocation");
    }
}

void Plu::VulkanGraphicsController::CreateFences()
{
    VkFenceCreateInfo fenceCreateInfo{};
    fenceCreateInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fenceCreateInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;

    for (UInt32 i = 0; i < FramesInFlight; i++) {
        VkResult res = VK_NOT_READY;
        res = vkCreateFence(mPluVkContext.LogicalDevice, &fenceCreateInfo, nullptr, &mInFlightFences[i]);
        if (res != VK_SUCCESS) {
            throw std::runtime_error("Fences Creation");
        }
    }
}

void Plu::VulkanGraphicsController::LoadShaderInternal(const TUsePointer<Shader>& shader, bool lockMutex)
{
    TOwningPointer<std::lock_guard<std::mutex>> guard = nullptr;
    if (lockMutex) {
        guard = CreateOwning<std::lock_guard<std::mutex>>(mPipelineShaderMutex);
    }
    if (mLoadedShaders.Contains(shader)) return;
    shader->LoadPrecompiledCodeFromDisk();

    ThreadObjectCreationContext ctx(GetMainThreadId());
    ThreadCreationLock lock(ctx);

    TUsePointer<APIShader> newApiShader = mAppInfo->AppObjectManager->CreateObjectForThread<VulkanShader>(lock);
    if (newApiShader->CreateShader(shader, &mPluVkContext)) {
        mShaders.PushBack(newApiShader);
        mLoadedShaders.PushBack(shader);
    } else {
        shader->FreePrecompiledCode();
        mAppInfo->AppObjectManager->DestroyObject(newApiShader->GetObjectHandle());
    }
}

void Plu::VulkanGraphicsController::DestroyPipeline(bool lockMutex)
{
    TOwningPointer<std::lock_guard<std::mutex>> guard = nullptr;
    if (lockMutex) {
        guard = CreateOwning<std::lock_guard<std::mutex>>(mPipelineShaderMutex);
    }
    if (mPluVkContext.GraphicsPipeline) {
        vkDestroyPipeline(mPluVkContext.LogicalDevice, mPluVkContext.GraphicsPipeline, nullptr);
    }
    mPluVkContext.GraphicsPipeline = nullptr;
}

void Plu::VulkanGraphicsController::CleanupAfterWindow(TUsePointer<IWindow> window)
{
    std::lock_guard guard(mSwapchainMutex);
    if (!mHandledWindows.Contains(window->GetWindowID())) return;
    WaitDeviceIdle(&mPluVkContext);
    mHandledWindows.Remove(window->GetWindowID());
    CleanupSwapchain(window);
    PluVkWindowContext* windowCtx = &mPluVkContext.WindowContexts[window->GetWindowID()];
    for (auto semaphore : windowCtx->ImageAvailableSemaphores) {
        vkDestroySemaphore(mPluVkContext.LogicalDevice, semaphore, nullptr);
    }
    for (auto semaphore : windowCtx->RenderFinishedSemaphores) {
        vkDestroySemaphore(mPluVkContext.LogicalDevice, semaphore, nullptr);
    }
    vkDestroySurfaceKHR(mPluVkContext.Instance, windowCtx->Surface, nullptr);
    mPluVkContext.WindowContexts.Remove(window->GetWindowID());
}

void Plu::VulkanGraphicsController::CleanupSwapchain(TUsePointer<IWindow> window)
{
    WaitDeviceIdle(&mPluVkContext);
    PluVkWindowContext* windowCtx = &mPluVkContext.WindowContexts[window->GetWindowID()];
    for (auto view : windowCtx->Views) {
        mAppInfo->AppObjectManager->DestroyObject(view->GetObjectHandle());
    }
    vkDestroySwapchainKHR(mPluVkContext.LogicalDevice, windowCtx->Swapchain, nullptr);
}

bool Plu::VulkanGraphicsController::IsReadyToRender()
{
    return mIsReadyToRender.load();
}

Plu::String Plu::VulkanGraphicsController::APIShaderLangName()
{
    return "SpirV";
}

void Plu::VulkanGraphicsController::LoadShader(TUsePointer<Shader> shader)
{
    LoadShaderInternal(shader, true);
}

void Plu::VulkanGraphicsController::LoadMesh(TUsePointer<StaticMesh> staticMesh)
{
    mAppInfo->AppThreadPool->Run([staticMesh, this]() {
        if (!staticMesh) return;
        if (mMeshesBuffers.Contains(staticMesh->Uuid)) return;
        if (!mMeshesInLoading.Insert(staticMesh->Uuid)) return;
        ThreadObjectCreationContext ctx(GetMainThreadId());
        ThreadCreationLock lock(ctx);
        TOwningPointer<IndexBuffer> indexBuffer = CreateOwningForThread<IndexBuffer>(lock, &staticMesh->StaticMeshData.Indices, &mPluVkContext);
        TOwningPointer<VertexBuffer> vertexBuffer = CreateOwningForThread<VertexBuffer>(lock, &staticMesh->StaticMeshData.Vertices, &mPluVkContext);
        lock.Release();
        mMeshesBuffers.Insert(staticMesh->Uuid, {std::move(indexBuffer), std::move(vertexBuffer)});
        PLU_CORE_TRACE("VkAPI Static Mesh Loaded!");
        mMeshesInLoading.Remove(staticMesh->Uuid);
    }, ETaskPrority::BACKGROUND);
}

void Plu::VulkanGraphicsController::LoadMesh(TUsePointer<SkeletalMesh> skeletalMesh)
{
    PLU_CORE_CRITICAL("VkAPI Skeletal meshes not supported! yet!");
    PLU_DEBUGBREAK();
}

Plu::PluUUID Plu::VulkanGraphicsController::CreateRenderTarget(
    RenderTargetInfo *renderTargetInfo)
{
    PluUUIDType id = mCurrentRenderTargetID.fetch_add(1, std::memory_order_acq_rel);
    PluUUID uuid(id);
    ThreadObjectCreationContext ctx(GetMainThreadId());
    ThreadCreationLock lock(ctx);
    UInt32 infoChannels = 0;
    PLU_CORE_ASSERT(renderTargetInfo->Type != RenderTargetType::DEPTH, "Depth Render Target not supported yet!")
    VkFormat renderTargetFormat;
    switch (renderTargetInfo->Type) {
        case RenderTargetType::COLOR1:
            renderTargetFormat = VK_FORMAT_R8_UNORM;
            infoChannels = 1;
            break;
        case RenderTargetType::COLOR3:
            renderTargetFormat = VK_FORMAT_B8G8R8A8_UNORM;
            infoChannels = 4;
            break;
        case RenderTargetType::DEPTH:
            infoChannels = -1;
            break;
    }
    TOwningPointer<ImageInfo> imageInfo = ImageInfo::CreateEmpty(renderTargetInfo->Width, renderTargetInfo->Height, infoChannels);
    TUsePointer<TextureImage> image = mAppInfo->AppObjectManager->CreateObjectForThread<TextureImage>(lock,
        imageInfo,
        renderTargetFormat,
        VK_IMAGE_TILING_OPTIMAL,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
        &mPluVkContext
    );
    TUsePointer<TextureView> imageView = mAppInfo->AppObjectManager->CreateObjectForThread<TextureView>(lock,
        image.GetRaw(),
        &mPluVkContext
    );
    TransitionImageLayout(*image->GetVulkanImage(), renderTargetFormat, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, &mPluVkContext);
    mRenderTargets.Insert(uuid, {image, imageView, uuid});
    PLU_CORE_INFO("VkAPI Render Target Created!");
    return uuid;
}

void Plu::VulkanGraphicsController::ResizeRenderTarget(PluUUID renderTargetUUID, int w, int h)
{
    if (!mRenderTargets.Contains(renderTargetUUID)) {
        PLU_CORE_ERROR("You dumbass! Provide a valid uuid for render target!");
        return;
    }
    mTargetsToResize.PushBack({renderTargetUUID, {w,h}});
}

ImTextureID Plu::VulkanGraphicsController::GetImGuiTexture(PluUUIDType renderTarget)
{
    if (!mRenderTargets.Contains(renderTarget)) {
        PLU_CORE_ERROR("Invalid Render Target UUID!");
        return ImTextureID_Invalid;
    }
    RenderTargetVkImpl impl;
    mRenderTargets.Find(renderTarget, impl);
    return mImGuiRendererBackend->CreateTextureForImGui(*impl.View->GetVulkanImageView());
}

bool Plu::VulkanGraphicsController::IsMeshLoaded(TUsePointer<StaticMesh> staticMesh)
{
    return IsMeshLoaded(staticMesh->Uuid, false);
}

bool Plu::VulkanGraphicsController::IsMeshLoaded(TUsePointer<SkeletalMesh> skeletalMesh)
{
    return false;
}

void Plu::VulkanGraphicsController::RenderView(Plu::RenderView *renderView)
{
    if (!mCommandBuffersStarted.load(std::memory_order_relaxed)) {
        PLU_CORE_ERROR("Command buffers have not begun! Cannot render!");
        return;
    }
    TUsePointer<TextureImage> image;
    TUsePointer<TextureView> view;
    RenderTargetVkImpl targetImpl;
    mRenderTargets.Find(renderView->TargetID, targetImpl);
    image = targetImpl.Image;
    view = targetImpl.View;
    if (!image || !view || *image->GetVulkanImage() == nullptr) {
        PLU_CORE_ERROR("Invalid Image for Rendering!");
        return;
    }
    renderView->View.CalculateProjectionMatrix({image->GetInfo()->GetWidth(), image->GetInfo()->GetHeight()});
    renderView->View.Projection[1][1] *= -1;

    VkImageMemoryBarrier2 colorAttachmentBarrier{};
    colorAttachmentBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    colorAttachmentBarrier.srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    colorAttachmentBarrier.srcAccessMask = 0;
    colorAttachmentBarrier.dstStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    colorAttachmentBarrier.dstAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
    colorAttachmentBarrier.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    colorAttachmentBarrier.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    colorAttachmentBarrier.image = *image->GetVulkanImage();
    colorAttachmentBarrier.subresourceRange = {.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .levelCount = 1, .layerCount = 1 };
    StaticArray<VkImageMemoryBarrier2, 1> outputBarriers{
        colorAttachmentBarrier
    };
    VkDependencyInfo barrierDependencyInfo{};
    barrierDependencyInfo.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    barrierDependencyInfo.imageMemoryBarrierCount = outputBarriers.Size();
    barrierDependencyInfo.pImageMemoryBarriers = outputBarriers.Data();
    vkCmdPipelineBarrier2(mCommandBuffers[mCurrentFrame], &barrierDependencyInfo);

    Vec3 backColor = Vec3(0,0,0);
    VkClearValue clearColor = {backColor.r, backColor.g, backColor.b, 1.0f};

    VkRenderingAttachmentInfo colorAttachment{};
    colorAttachment.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    colorAttachment.imageView = *view->GetVulkanImageView();
    colorAttachment.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    colorAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    colorAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    colorAttachment.clearValue = clearColor;

    VkRenderingInfo renderingInfo{};
    renderingInfo.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
    renderingInfo.renderArea = {{0, 0}, {image->GetInfo()->GetWidth(),image->GetInfo()->GetHeight()}};
    renderingInfo.layerCount = 1;
    renderingInfo.colorAttachmentCount = 1;
    renderingInfo.pColorAttachments = &colorAttachment;

    vkCmdBeginRendering(mCommandBuffers[mCurrentFrame], &renderingInfo);
    if (mPluVkContext.GraphicsPipeline) {
        vkCmdBindPipeline(mCommandBuffers[mCurrentFrame], VK_PIPELINE_BIND_POINT_GRAPHICS, mPluVkContext.GraphicsPipeline);
    }

    VkViewport viewport{};
    viewport.x = 0.0f;
    viewport.y = 0.0f;
    viewport.width = static_cast<float>(image->GetInfo()->GetWidth());
    viewport.height = static_cast<float>(image->GetInfo()->GetHeight());
    viewport.maxDepth = 1.0f;
    viewport.minDepth = 0.0f;
    vkCmdSetViewport(mCommandBuffers[mCurrentFrame], 0 , 1, &viewport);

    VkRect2D scissor{};
    scissor.offset = {.x = 0,.y = 0};
    scissor.extent = {image->GetInfo()->GetWidth(),image->GetInfo()->GetHeight()};
    vkCmdSetScissor(mCommandBuffers[mCurrentFrame], 0, 1, &scissor);

    ShaderFrameData frameData;
    frameData.ProjectionMatrix = renderView->View.Projection;
    frameData.ViewMatrix = renderView->View.View;
    frameData.Time = 0;
    frameData.TimeF = 0.0f;
    mFrameData[mCurrentFrame]->CopyToBuffer(&frameData);

    for (UInt64 i = 0; i < renderView->OpaqueItems.Size(); i++) {
        RenderItem* opaqueItem = &renderView->OpaqueItems[i];
        if (opaqueItem->InstanceCount > 1) {
            PLU_CORE_ERROR("VkAPI, Multi Instance Draw calls are not supported yet");
            continue;
        }
        if (!IsMeshLoaded(opaqueItem->Mesh, false)) {
            continue;
        }

        TUsePointer<IndexBuffer> indexBuffer;
        TUsePointer<VertexBuffer> vertexBuffer;
        mMeshesBuffers.Visit(opaqueItem->Mesh, [&vertexBuffer, &indexBuffer](std::pair<TOwningPointer<IndexBuffer>, TOwningPointer<VertexBuffer>> buffers) {
            indexBuffer = buffers.first;
            vertexBuffer = buffers.second;
        });

        VkDeviceSize offsets[] = {0};
        vkCmdBindDescriptorSets(mCommandBuffers[mCurrentFrame], VK_PIPELINE_BIND_POINT_GRAPHICS, mPluVkContext.PipelineLayout, 0,1,&mDescriptorSet,0, nullptr);
        vkCmdBindVertexBuffers(mCommandBuffers[mCurrentFrame], 0,1,vertexBuffer->GetVulkanBuffer(), offsets);
        vkCmdBindIndexBuffer(mCommandBuffers[mCurrentFrame], *indexBuffer->GetVulkanBuffer(), 0 , VK_INDEX_TYPE_UINT32);

        PushConstants pc{};
        pc.ModelMatrix = renderView->Instances[opaqueItem->FirstInstance];
        pc.FrameData = mFrameData[mCurrentFrame]->GetAddress();

        vkCmdPushConstants(mCommandBuffers[mCurrentFrame], mPluVkContext.PipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);

        vkCmdDrawIndexed(mCommandBuffers[mCurrentFrame], static_cast<UInt32>(indexBuffer->GetElementCount()), 1, 0, 0, 0);
    }

    vkCmdEndRendering(mCommandBuffers[mCurrentFrame]);

    VkImageMemoryBarrier2 barrierPresent{};
    barrierPresent.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    barrierPresent.srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    barrierPresent.srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
    barrierPresent.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
    barrierPresent.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
    barrierPresent.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    barrierPresent.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    barrierPresent.image = *image->GetVulkanImage();
    barrierPresent.subresourceRange = {.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .levelCount = 1, .layerCount = 1 };

    VkDependencyInfo barrierPresentDependencyInfo{};
    barrierPresentDependencyInfo.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    barrierPresentDependencyInfo.imageMemoryBarrierCount = 1;
    barrierPresentDependencyInfo.pImageMemoryBarriers = &barrierPresent;
    vkCmdPipelineBarrier2(mCommandBuffers[mCurrentFrame], &barrierPresentDependencyInfo);
}

void Plu::VulkanGraphicsController::HandleNewWindow(TUsePointer<IWindow> window)
{
    if (std::this_thread::get_id() != GetMainThreadId()) {
        PLU_CORE_ERROR("VkAPI Handling of new windows can only happen on main thread!");
        return;
    }
    std::lock_guard guard(mSwapchainMutex);
    if (mHandledWindows.Contains(window->GetWindowID())) return;
    CreateSurface(window);
    CreateSwapchain(window);
    CreateSwapchainImageViews(window);
    CreateSemaphores(window);
    mHandledWindows.Insert(window->GetWindowID());
    PLU_CORE_INFO("VkAPI New window handled by Vulkan API");

    window->SubscribeToEvent("WindowResized", [window, this](void* data) {
        HandleWindowResize(window);
    });
}

void Plu::VulkanGraphicsController::HandleWindowResize(TUsePointer<IWindow> window)
{
    if (window->GetWidth() == 0 || window->GetHeight() == 0) return;
    CleanupSwapchain(window);

    CreateSwapchain(window);
    CreateSwapchainImageViews(window);
}

Plu::TOwningPointer<Plu::IImGuiRendererBackend> Plu::VulkanGraphicsController::CreateImGuiRendererBackend()
{
    TOwningPointer<VulkanImGuiRendererBackend> backend = CreateOwning<VulkanImGuiRendererBackend>(&mPluVkContext, SwapchainImageFormat);
    mImGuiRendererBackend = backend;
    return backend;
}

void Plu::VulkanGraphicsController::RequestPipelineRebuild()
{
    mRebuildPipeline.store(true);
}

void Plu::VulkanGraphicsController::Init(TUsePointer<SceneRenderer> sceneRenderer)
{
    mSceneRenderer = sceneRenderer;
    mAppInfo->AppWindowsManager->SubscribeToEvent("NewWindow", [this](void* data) {
        TUsePointer<IWindow>* window = static_cast<TUsePointer<IWindow> *>(data);
        HandleNewWindow(*window);
    });
    mAppInfo->AppWindowsManager->SubscribeToEvent("TeardownWindow", [this](void* data) {
        TUsePointer<IWindow> window = *static_cast<TUsePointer<IWindow> *>(data);
        CleanupAfterWindow(window);
    });
    mAppInfo->AppThreadPool->Run([this]() {
        PLU_CORE_INFO("VkAPI Initializing Vulkan Graphics API...");

        CreateInstance();
        ChoosePhysicalDevice(PhysicalDevicePreference::Discrete);
        CreateLogicalDeviceAndQueues();
        CreateAllocator();

        CreateDescriptorPool();
        CreateDescriptorSetLayout();
        AllocateDescriptorSet();
        PrepareShaderData();

        CreatePipelineLayout();
        CreatePipeline(true);

        CreateCommandPool();
        AllocateCommandBuffers();
        CreateFences();

        PLU_CORE_INFO("VkAPI Initialized Vulkan Graphics API");
        mIsReadyToRender.store(true);
    });
}

void Plu::VulkanGraphicsController::RenderWindow(UInt32 window, UInt32 imageIdx)
{
    VkImageMemoryBarrier2 colorAttachmentBarrier{};
    colorAttachmentBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    colorAttachmentBarrier.srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    colorAttachmentBarrier.srcAccessMask = 0;
    colorAttachmentBarrier.dstStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    colorAttachmentBarrier.dstAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
    colorAttachmentBarrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    colorAttachmentBarrier.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    colorAttachmentBarrier.image = mPluVkContext.WindowContexts[window].Images[imageIdx];
    colorAttachmentBarrier.subresourceRange = {.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .levelCount = 1, .layerCount = 1 };
    StaticArray<VkImageMemoryBarrier2, 1> outputBarriers{
        colorAttachmentBarrier
    };
    VkDependencyInfo barrierDependencyInfo{};
    barrierDependencyInfo.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    barrierDependencyInfo.imageMemoryBarrierCount = outputBarriers.Size();
    barrierDependencyInfo.pImageMemoryBarriers = outputBarriers.Data();
    vkCmdPipelineBarrier2(mCommandBuffers[mCurrentFrame], &barrierDependencyInfo);

    Vec3 backColor = mAppInfo->AppWindowsManager->GetWindow(window)->GetWindowProperties().BackgroundColor;
    VkClearValue clearColor = {backColor.r, backColor.g, backColor.b, 1.0f};

    VkRenderingAttachmentInfo colorAttachment{};
    colorAttachment.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    colorAttachment.imageView = *mPluVkContext.WindowContexts[window].Views[imageIdx]->GetVulkanImageView();
    colorAttachment.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    colorAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    colorAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    colorAttachment.clearValue = clearColor;

    VkRenderingInfo renderingInfo{};
    renderingInfo.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
    renderingInfo.renderArea = {{0, 0}, mPluVkContext.WindowContexts[window].Extent};
    renderingInfo.layerCount = 1;
    renderingInfo.colorAttachmentCount = 1;
    renderingInfo.pColorAttachments = &colorAttachment;

    vkCmdBeginRendering(mCommandBuffers[mCurrentFrame], &renderingInfo);
    if (mPluVkContext.GraphicsPipeline) {
        vkCmdBindPipeline(mCommandBuffers[mCurrentFrame], VK_PIPELINE_BIND_POINT_GRAPHICS, mPluVkContext.GraphicsPipeline);
    }

    VkViewport viewport{};
    viewport.x = 0.0f;
    viewport.y = 0.0f;
    viewport.width = static_cast<float>(mPluVkContext.WindowContexts[window].Extent.width);
    viewport.height = static_cast<float>(mPluVkContext.WindowContexts[window].Extent.height);
    viewport.maxDepth = 1.0f;
    viewport.minDepth = 0.0f;
    vkCmdSetViewport(mCommandBuffers[mCurrentFrame], 0 , 1, &viewport);

    VkRect2D scissor{};
    scissor.offset = {.x = 0,.y = 0};
    scissor.extent = mPluVkContext.WindowContexts[window].Extent;
    vkCmdSetScissor(mCommandBuffers[mCurrentFrame], 0, 1, &scissor);

    if (mImGuiRendererBackend) {
        mImGuiRendererBackend->RecordWindow(window, mCommandBuffers[mCurrentFrame]);
    }
    vkCmdEndRendering(mCommandBuffers[mCurrentFrame]);

    VkImageMemoryBarrier2 barrierPresent{};
    barrierPresent.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    barrierPresent.srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    barrierPresent.srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
    barrierPresent.dstStageMask = VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT;
    barrierPresent.dstAccessMask = 0;
    barrierPresent.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    barrierPresent.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    barrierPresent.image = mPluVkContext.WindowContexts[window].Images[imageIdx];
    barrierPresent.subresourceRange = {.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .levelCount = 1, .layerCount = 1 };

    VkDependencyInfo barrierPresentDependencyInfo{};
    barrierPresentDependencyInfo.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    barrierPresentDependencyInfo.imageMemoryBarrierCount = 1;
    barrierPresentDependencyInfo.pImageMemoryBarriers = &barrierPresent;
    vkCmdPipelineBarrier2(mCommandBuffers[mCurrentFrame], &barrierPresentDependencyInfo);
}

void Plu::VulkanGraphicsController::ResizeRenderTargetImpl(PluUUID uuid, IVec2 size)
{
    TUsePointer<TextureImage> image;
    TUsePointer<TextureView> view;
    RenderTargetVkImpl targetImpl;
    if (!mRenderTargets.Find(uuid, targetImpl)) {
        PLU_CORE_ERROR("Something went seriously wrong!");
        return;
    }
    view = targetImpl.View;
    image = targetImpl.Image;
    VkFormat oldFormat = image->GetImageFormat();
    mTargetsToDestroy.PushBack({0, targetImpl});
    mRenderTargets.Remove(uuid);
    image = nullptr;
    view = nullptr;
    TOwningPointer<ImageInfo> imageInfo = ImageInfo::CreateEmpty(size.x, size.y, 4);

    EngineObjectHandle imageH = mAppInfo->AppObjectManager->CreateObject<TextureImage>(
        imageInfo,
        oldFormat,
        VK_IMAGE_TILING_OPTIMAL,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
        &mPluVkContext
    );
    image = mAppInfo->AppObjectManager->GetObjectAsUser<TextureImage>(imageH);
    EngineObjectHandle viewH = mAppInfo->AppObjectManager->CreateObject<TextureView>(
        image.GetRaw(),
        &mPluVkContext
    );
    view = mAppInfo->AppObjectManager->GetObjectAsUser<TextureView>(viewH);
    TransitionImageLayout(*image->GetVulkanImage(), oldFormat, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, &mPluVkContext);
    mRenderTargets.Insert(uuid, {image, view, uuid});
}

void Plu::VulkanGraphicsController::DestroyRenderTarget(RenderTargetVkImpl rtVkImpl) {
    mImGuiRendererBackend->DestroyTextureForImGui(*rtVkImpl.View->GetVulkanImageView());
    mAppInfo->AppObjectManager->DestroyObject(rtVkImpl.Image->GetObjectHandle());
    mAppInfo->AppObjectManager->DestroyObject(rtVkImpl.View->GetObjectHandle());
}

bool Plu::VulkanGraphicsController::IsMeshLoaded(PluUUID uuid, bool skeletal)
{
    if (skeletal) {
        return false;
    } else {
        return mMeshesBuffers.Contains(uuid);
    }
}

void Plu::VulkanGraphicsController::OnUpdate(float deltaTime)
{
    std::lock_guard guardPipeline(mPipelineShaderMutex);
    std::lock_guard guardSwapchain(mSwapchainMutex);

    for (int i = 0; i < mTargetsToDestroy.Size(); i++) {
        mTargetsToDestroy[i].first++;
        if (mTargetsToDestroy[i].first > FramesInFlight + 2) {
            DestroyRenderTarget(mTargetsToDestroy[i].second);
            mTargetsToDestroy.RemoveAt(i);
        }
    }

    if (mRebuildPipeline.load() && mIsReadyToRender.load()) {
        mRebuildPipeline.store(false);
        WaitDeviceIdle(&mPluVkContext);
        PLU_CORE_INFO("VkAPI Rebuilding Pipeline...");
        DestroyPipeline(false);
        CreatePipeline(false);
        PLU_CORE_INFO("VkAPI Rebuilt Pipeline!");
    }

    if (mIsReadyToRender.load()) {
        mTargetsToResize.ForEach([this](UInt64 i, std::pair<PluUUIDType, IVec2>& target) {
            ResizeRenderTargetImpl(target.first, target.second);
        });
        mTargetsToResize.Clear();
    }

    if (mHandledWindows.IsEmpty() || !mIsReadyToRender.load()) {
        FinishedRenderScenes();
        return;
    }

    //Actual render
    vkWaitForFences(mPluVkContext.LogicalDevice, 1, &mInFlightFences[mCurrentFrame], VK_TRUE, std::numeric_limits<UInt64>::max());

    DynamicArray<std::pair<UInt32, UInt32>> acquiredImages(mPluVkContext.WindowContexts.Size());

    UInt64 acquireTimeout = kFrameAcquireTimeoutNs;
    auto tryAcquireImage = [this, &acquiredImages, &acquireTimeout](UInt32 windowID) {
        TUsePointer<IWindow> window = mAppInfo->AppWindowsManager->GetWindow(windowID);
        if (!window || window->IsWindowMinimized()) return;
        const UInt64 timeout = acquireTimeout;
        acquireTimeout = 0;
        UInt32 imageIndex;
        VkResult res = vkAcquireNextImageKHR(
            mPluVkContext.LogicalDevice, mPluVkContext.WindowContexts[windowID].Swapchain,
            timeout,
            mPluVkContext.WindowContexts[windowID].ImageAvailableSemaphores[mCurrentFrame],
            VK_NULL_HANDLE,
            &imageIndex
        );
        if (res == VK_SUCCESS || res == VK_SUBOPTIMAL_KHR) {
            acquiredImages.PushBack({windowID, imageIndex});
        } else if (res == VK_ERROR_OUT_OF_DATE_KHR) {
            HandleWindowResize(window);
        }
    };

    const UInt32 mainWindowID = mAppInfo->AppWindow->GetWindowID();
    if (mHandledWindows.Contains(mainWindowID)) tryAcquireImage(mainWindowID);
    mHandledWindows.ForEach([&tryAcquireImage, mainWindowID](UInt32 windowID) {
        if (windowID != mainWindowID) tryAcquireImage(windowID);
    });
    if (acquiredImages.IsEmpty()) {
        FinishedRenderScenes();
        return;
    }

    vkResetFences(mPluVkContext.LogicalDevice, 1, &mInFlightFences[mCurrentFrame]);
    vkResetCommandBuffer(mCommandBuffers[mCurrentFrame], 0);

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;

    VkResult res = vkBeginCommandBuffer(mCommandBuffers[mCurrentFrame], &beginInfo);
    if (res != VK_SUCCESS) {
        throw std::runtime_error("Begin Command Buffer!");
    }
    mCommandBuffersStarted.store(true, std::memory_order_relaxed);

    HashMap<TUsePointer<SceneWorld>, DynamicArray<std::pair<UInt64, CameraView>>>* viewsToRender = mAppInfo->AppScenesManager->GetViewsToRender();
    for (std::pair<const TUsePointer<SceneWorld>, DynamicArray<std::pair<UInt64, CameraView>>> scene: *viewsToRender) {
        if (!scene.first.IsValid()) continue;
        mSceneRenderer->RenderScene(scene.first, &scene.second, deltaTime);
    }
    FinishedRenderScenes();

    UInt32* indicies = static_cast<UInt32 *>(malloc(sizeof(UInt32) * acquiredImages.Size()));
    VkSwapchainKHR* swapchains = static_cast<VkSwapchainKHR *>(malloc(sizeof(VkSwapchainKHR) * acquiredImages.Size()));
    VkSemaphore* waitSemaphores = static_cast<VkSemaphore *>(malloc(sizeof(VkSemaphore) * acquiredImages.Size()));
    VkSemaphore* signalSemaphores = static_cast<VkSemaphore *>(malloc(sizeof(VkSemaphore) * acquiredImages.Size()));

    for (UInt32 i = 0; i < acquiredImages.Size(); i++) {
        RenderWindow(acquiredImages[i].first, acquiredImages[i].second);

        indicies[i] = acquiredImages[i].second;
        swapchains[i] = mPluVkContext.WindowContexts[acquiredImages[i].first].Swapchain;
        waitSemaphores[i] = mPluVkContext.WindowContexts[acquiredImages[i].first].ImageAvailableSemaphores[mCurrentFrame];
        signalSemaphores[i] = mPluVkContext.WindowContexts[acquiredImages[i].first].RenderFinishedSemaphores[acquiredImages[i].second];
    }

    mCommandBuffersStarted.store(false, std::memory_order_relaxed);
    res = vkEndCommandBuffer(mCommandBuffers[mCurrentFrame]);
    if (res != VK_SUCCESS) {
        throw std::runtime_error("End Command Buffer!");
    }


    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;

    DynamicArray<VkPipelineStageFlags> waitStages(acquiredImages.Size());
    for (UInt32 i = 0; i < acquiredImages.Size(); i++) {
        waitStages.PushBack(VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
    }
    submitInfo.waitSemaphoreCount = acquiredImages.Size();
    submitInfo.pWaitSemaphores = waitSemaphores;
    submitInfo.pWaitDstStageMask = waitStages.Data();

    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &mCommandBuffers[mCurrentFrame];

    submitInfo.signalSemaphoreCount = acquiredImages.Size();
    submitInfo.pSignalSemaphores = signalSemaphores;

    std::unique_lock queueGuard(mPluVkContext.QueueMutex);
    res = vkQueueSubmit(mPluVkContext.GraphicsQueue, 1, &submitInfo, mInFlightFences[mCurrentFrame]);
    if (res != VK_SUCCESS) {
        throw std::runtime_error("Queue Submit");
    }

    VkPresentInfoKHR presentInfo{};
    presentInfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    presentInfo.waitSemaphoreCount = acquiredImages.Size();
    presentInfo.pWaitSemaphores = signalSemaphores;

    presentInfo.swapchainCount = acquiredImages.Size();
    presentInfo.pSwapchains = swapchains;
    presentInfo.pImageIndices = indicies;

    vkQueuePresentKHR(mPluVkContext.GraphicsQueue, &presentInfo);
    queueGuard.unlock();
    mCurrentFrame = (mCurrentFrame + 1) % FramesInFlight;

    free(indicies);
    free(signalSemaphores);
    free(waitSemaphores);
    free(swapchains);
}

void Plu::VulkanGraphicsController::Shutdown()
{
    if (mPluVkContext.LogicalDevice) WaitDeviceIdle(&mPluVkContext);

    mRenderTargets.ForEach([this](UInt64 idx, RenderTargetVkImpl img) {
        mAppInfo->AppObjectManager->DestroyObject(img.View->GetObjectHandle());
        mAppInfo->AppObjectManager->DestroyObject(img.Image->GetObjectHandle());
    });
    mRenderTargets.Clear();

    CleanupAfterWindow(mAppInfo->AppWindow);
    mShaders.ForEach([this](auto idx, const auto& shader) {
        mAppInfo->AppObjectManager->DestroyObject(shader->GetObjectHandle());
    });
    mLoadedShaders.ForEach([](auto idx, const auto& shader) {
        shader->FreePrecompiledCode();
    });
    mMeshesBuffers.Clear();
    DestroyThreadCommandPools(&mPluVkContext);
    DestroyDebugMessenger();
}
