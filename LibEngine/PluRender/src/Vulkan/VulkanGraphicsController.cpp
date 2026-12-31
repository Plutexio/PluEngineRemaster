//
// Created by Plutex on 11/25/26.
//

#define VMA_IMPLEMENTATION
#include "PluEngine/Vulkan/VulkanGraphicsController.h"

#include "PluBase/ThreadAffinity.h"
#include "PluEngine/Vulkan/Images/TextureView.h"
#include "PluEngine/Vulkan/Images/TextureSampler.h"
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

#include <algorithm>
#include <cstring>

#include "PluEngine/AssetCore/EngineAssetManager.h"
#include "PluEngine/AssetTypes/ShaderInfo/ShaderInfo.h"
#include "PluEngine/AssetTypes/Material/Material.h"
#include "PluEngine/Vulkan/Objects/GraphicsPipeline.h"
#include "PluEngine/Vulkan/Utils/ImageUtils.h"
#include "EngineAssets.h"


namespace
{
    constexpr const char* kVulkanValidationLayerName = "VK_LAYER_KHRONOS_validation";

    // Only the formats render targets use.
    const char* GetFormatName(VkFormat format)
    {
        switch (format) {
            case VK_FORMAT_R8_UNORM: return "R8";
            case VK_FORMAT_B8G8R8A8_UNORM: return "BGRA8";
            case VK_FORMAT_D32_SFLOAT_S8_UINT: return "D32F S8";
            case VK_FORMAT_D24_UNORM_S8_UINT: return "D24 S8";
            default: return "Unknown";
        }
    }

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

    void WriteMaterialParameter(char* bufferMemory, UInt64 bufferSize, const Plu::MaterialParameter& param, UInt32 textureID)
    {
        const Plu::ShaderParameter& shaderParam = param.ShaderParam;
        if (!param.Data || !param.PrimType || shaderParam.Offset < 0) return;
        const UInt64 offset = static_cast<UInt64>(shaderParam.Offset);
        if (offset + shaderParam.Size > bufferSize) return;

        const UInt64 elementCount = static_cast<UInt64>(std::max(shaderParam.NumElements, 1));
        const UInt64 hostSize = param.PrimType->TypeSize * elementCount;
        char* destination = bufferMemory + offset;

        if (param.ShaderParam.IsTextureParam()) {
            struct
            {
                UInt32 X;
                UInt32 Y;
            } X{};
            X.X = textureID;
            X.Y = 0;
            memcpy(destination, &X, sizeof(X));
            return;
        }

        if (hostSize == shaderParam.Size) {
            memcpy(destination, param.Data, hostSize);
            return;
        }

        if (shaderParam.Type == "Bool" && shaderParam.Size == sizeof(UInt32) * elementCount) {
            const bool* source = static_cast<const bool*>(param.Data);
            for (UInt64 element = 0; element < elementCount; element++) {
                const UInt32 value = source[element] ? 1u : 0u;
                memcpy(destination + element * sizeof(UInt32), &value, sizeof(UInt32));
            }
        }
    }
}

bool Plu::RenderTargetVkImpl::HasColor() const
{
    return Image && View;
}
bool Plu::RenderTargetVkImpl::HasDepth() const
{
    return DepthView && DepthImage;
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
    enabledVk12Features.descriptorBindingPartiallyBound = true;
    enabledVk12Features.descriptorBindingSampledImageUpdateAfterBind = true;
    enabledVk12Features.descriptorBindingUpdateUnusedWhilePending = true;
    enabledVk12Features.shaderSampledImageArrayNonUniformIndexing = true;
    enabledVk12Features.descriptorBindingVariableDescriptorCount = true;
    enabledVk12Features.runtimeDescriptorArray = true;
    enabledVk12Features.bufferDeviceAddress = true;
    enabledVk12Features.scalarBlockLayout = true;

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

void Plu::VulkanGraphicsController::CreateDescriptorPool()
{
    VkDescriptorPoolSize texturesPoolSize{};
    texturesPoolSize.type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    texturesPoolSize.descriptorCount = MaxTextures;

    DynamicArray<VkDescriptorPoolSize> sizes = {texturesPoolSize};

    VkDescriptorPoolCreateInfo poolCreateInfo{};
    poolCreateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolCreateInfo.maxSets = 1;
    poolCreateInfo.poolSizeCount = sizes.Size();
    poolCreateInfo.pPoolSizes = sizes.Data();
    poolCreateInfo.flags = VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT;
    vkCreateDescriptorPool(mPluVkContext.LogicalDevice, &poolCreateInfo, nullptr, &mPluVkContext.DescriptorPool);
}


void Plu::VulkanGraphicsController::CreateDepthPreviewPipelineLayout()
{
    VkDescriptorSetLayoutBinding binding{};
    binding.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    binding.descriptorCount = 1;
    binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    VkDescriptorSetLayoutCreateInfo setLayoutCreateInfo{};
    setLayoutCreateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    setLayoutCreateInfo.bindingCount = 1;
    setLayoutCreateInfo.pBindings = &binding;
    if (vkCreateDescriptorSetLayout(mPluVkContext.LogicalDevice, &setLayoutCreateInfo, nullptr, &mPluVkContext.ImGuiTextureSetLayout) != VK_SUCCESS) {
        throw std::runtime_error("ImGui texture set layout creation");
    }

    VkPushConstantRange pushConstantRange{};
    pushConstantRange.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    pushConstantRange.size = sizeof(VulkanImGuiRendererBackend::DepthPreviewConstants);

    VkPipelineLayoutCreateInfo pipelineLayoutCreateInfo{};
    pipelineLayoutCreateInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pipelineLayoutCreateInfo.pushConstantRangeCount = 1;
    pipelineLayoutCreateInfo.pPushConstantRanges = &pushConstantRange;
    pipelineLayoutCreateInfo.setLayoutCount = 1;
    pipelineLayoutCreateInfo.pSetLayouts = &mPluVkContext.ImGuiTextureSetLayout;
    if (vkCreatePipelineLayout(mPluVkContext.LogicalDevice, &pipelineLayoutCreateInfo, nullptr, &mPluVkContext.DepthPreviewPipelineLayout) != VK_SUCCESS) {
        throw std::runtime_error("Depth preview pipeline layout creation");
    }
}

void Plu::VulkanGraphicsController::CreateDescriptorSetLayout()
{
    VkDescriptorBindingFlags bindingFlags[] = {
        VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT | VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT | VK_DESCRIPTOR_BINDING_UPDATE_UNUSED_WHILE_PENDING_BIT
    };
    VkDescriptorSetLayoutBindingFlagsCreateInfo flagsInfo{};
    flagsInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO;
    flagsInfo.bindingCount = 1;
    flagsInfo.pBindingFlags = bindingFlags;

    VkDescriptorSetLayoutBinding texturesBinding{};
    texturesBinding.binding = 0;
    texturesBinding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    texturesBinding.descriptorCount = MaxTextures;
    texturesBinding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_VERTEX_BIT;

    DynamicArray<VkDescriptorSetLayoutBinding> bindings = {texturesBinding};

    VkDescriptorSetLayoutCreateInfo layoutCreateInfo{};
    layoutCreateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layoutCreateInfo.pNext = &flagsInfo;
    layoutCreateInfo.bindingCount = bindings.Size();
    layoutCreateInfo.pBindings = bindings.Data();
    layoutCreateInfo.flags = VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT;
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
void Plu::VulkanGraphicsController::UpdateDescriptorSet(UInt64 index, TUsePointer<TextureView> view) const
{
    VkDescriptorImageInfo info;
    info.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    info.imageView = *view->GetVulkanImageView();
    info.sampler = *mSampler->GetVulkanSampler();

    VkWriteDescriptorSet writeDescSet{};
    writeDescSet.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writeDescSet.dstSet = mDescriptorSet;
    writeDescSet.dstBinding = 0;
    writeDescSet.descriptorCount = 1;
    writeDescSet.dstArrayElement = index;
    writeDescSet.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    writeDescSet.pImageInfo = &info;
    vkUpdateDescriptorSets(mPluVkContext.LogicalDevice, 1, &writeDescSet, 0, nullptr);
}

Plu::TUsePointer<Plu::PushConstantsBuffer<Plu::ShaderFrameData>> Plu::VulkanGraphicsController::AcquireViewDataBuffer()
{
    DynamicArray<TOwningPointer<PushConstantsBuffer<ShaderFrameData>>>& buffers = mViewDataBuffers[mCurrentFrame];
    if (mViewsRecordedThisFrame == buffers.Size()) {
        buffers.PushBack(CreateOwning<PushConstantsBuffer<ShaderFrameData>>(&mPluVkContext));
    }
    return buffers[mViewsRecordedThisFrame++];
}
void Plu::VulkanGraphicsController::CreateSampler()
{
    ThreadObjectCreationContext ctx(GetMainThreadId());
    ThreadCreationLock lok(ctx);
    mSampler = mAppInfo->AppObjectManager->CreateObjectForThread<TextureSampler>(lok, &mPluVkContext);

    for (UInt64 i = 0; i < MaxTextures; i++) {
        mTexturesFreeSlots.PushBack(i);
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
void Plu::VulkanGraphicsController::FindDepthFormat()
{
    DynamicArray<VkFormat> depthFormats = {VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D24_UNORM_S8_UINT};
    for (VkFormat format: depthFormats) {
        VkFormatProperties2 formatProps = {};
        formatProps.sType = VK_STRUCTURE_TYPE_FORMAT_PROPERTIES_2;
        vkGetPhysicalDeviceFormatProperties2(mPluVkContext.PhysicalDevice, format, &formatProps);
        constexpr VkFormatFeatureFlags requiredFeatures = VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
        if ((formatProps.formatProperties.optimalTilingFeatures & requiredFeatures) == requiredFeatures) {
            mPluVkContext.DepthFormat = format;
            return;
        }
    }
    PLU_CORE_CRITICAL("VkAPI No valid depth format");
    throw std::runtime_error("VkAPI No valid depth format");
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

Plu::DynamicArray<Plu::GraphicsPipelineState> Plu::VulkanGraphicsController::GetPipelineVariants(TUsePointer<VulkanShader> shader) const
{
    if (shader->PipelineKind == GraphicsPipelineKind::DepthPreview) {
        return {{shader, SwapchainImageFormat, VK_FORMAT_UNDEFINED}};
    }
    return {
        {shader, VK_FORMAT_B8G8R8A8_UNORM, mPluVkContext.DepthFormat},
        {shader, VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_UNDEFINED},
        {shader, VK_FORMAT_R8_UNORM, VK_FORMAT_UNDEFINED},
        {shader, VK_FORMAT_UNDEFINED, mPluVkContext.DepthFormat}
    };
}

Plu::TUsePointer<Plu::GraphicsPipeline> Plu::VulkanGraphicsController::FindPipeline(PluUUIDType shaderUuid, VkFormat colorFormat, VkFormat depthFormat) const
{
    GraphicsPipelineState state;
    state.Shader = mShaders.FindOr(shaderUuid, nullptr);
    if (!state.Shader) return nullptr;
    state.ColorFormat = colorFormat;
    state.DepthFormat = depthFormat;
    return mGraphicsPipelines.FindOr(state, nullptr);
}

void Plu::VulkanGraphicsController::NewShader(TUsePointer<Shader> shader, TUsePointer<ShaderInfo> shaderInfo)
{
    PLU_PROFILE_SCOPE("VulkanGraphicsController::NewShader");
    shader->FreePrecompiledCode();
    shader->LoadPrecompiledCodeFromDisk();

    TUsePointer<VulkanShader> previousShader = mShaders.FindOr(shaderInfo->Uuid, nullptr);

    ThreadObjectCreationContext ctx(GetMainThreadId());
    ThreadCreationLock lock(ctx);

    TUsePointer<VulkanShader> newApiShader = mAppInfo->AppObjectManager->CreateObjectForThread<VulkanShader>(lock);
    if (shaderInfo->Uuid == mDepthPreviewShaderUuid.load()) newApiShader->PipelineKind = GraphicsPipelineKind::DepthPreview;
    if (newApiShader->CreateShader(shader, &mPluVkContext)) {
        for (GraphicsPipelineState& state : GetPipelineVariants(newApiShader)) {
            TUsePointer<GraphicsPipeline> pipeline = mAppInfo->AppObjectManager->CreateObjectForThread<GraphicsPipeline>(lock);
            pipeline->Init(&state, &mPluVkContext);
            mGraphicsPipelines.InsertOrAssign(state, pipeline);
        }
        mShaders.InsertOrAssign(shaderInfo->Uuid, newApiShader);

        if (previousShader) {
            ShaderToDestroy toDestroy;
            toDestroy.Shader = previousShader;
            mShadersToDestroy.PushBack(toDestroy);
        }
    } else {
        shader->FreePrecompiledCode();
        mAppInfo->AppObjectManager->DestroyObject(newApiShader->GetObjectHandle());
    }
}
void Plu::VulkanGraphicsController::LoadSpecialShader(TUsePointer<Shader> shader, TUsePointer<ShaderInfo> shaderInfo,
                                                      SpecialShader type)
{
    switch (type) {
        case SpecialShader::NothingSpecial:
            break;
        case SpecialShader::Invalid:
            mPurpleShaderUuid.store(shaderInfo->Uuid);
            break;
        case SpecialShader::Normal:
            mNormalDebugShaderUuid.store(shaderInfo->Uuid);
            break;
        case SpecialShader::DepthPreview:
            mDepthPreviewShaderUuid.store(shaderInfo->Uuid);
            break;
    }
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
    RenderTargetVkImpl target;
    target.Uuid = uuid;
    target.CanBeSampled = renderTargetInfo->CanBeSampled;
    target.Type = renderTargetInfo->Type;
    target.Name = renderTargetInfo->Name.IsEmpty() ? String::Format("Render Target {0}", id) : renderTargetInfo->Name;
    CreateRenderTargetImages(target, {renderTargetInfo->Width, renderTargetInfo->Height});
    mRenderTargets.Insert(uuid, target);
    PLU_CORE_INFO("VkAPI Render Target Created!");
    return uuid;
}

void Plu::VulkanGraphicsController::CreateRenderTargetImages(RenderTargetVkImpl& target, IVec2 size)
{
    PLU_PROFILE_SCOPE("VulkanGraphicsController::CreateRenderTargetImages");
    ThreadObjectCreationContext ctx(GetMainThreadId());
    ThreadCreationLock lock(ctx);
    UInt32 infoChannels = 0;
    VkFormat colorFormat = VK_FORMAT_UNDEFINED;
    VkFormat depthFormat = VK_FORMAT_UNDEFINED;
    switch (target.Type) {
        case RenderTargetType::COLOR1:
            colorFormat = VK_FORMAT_R8_UNORM;
            infoChannels = 1;
            break;
        case RenderTargetType::COLOR3:
            colorFormat = VK_FORMAT_B8G8R8A8_UNORM;
            infoChannels = 4;
            break;
        case RenderTargetType::DEPTH:
            depthFormat = mPluVkContext.DepthFormat;
            break;
        case RenderTargetType::COLOR3D:
            colorFormat = VK_FORMAT_B8G8R8A8_UNORM;
            depthFormat = mPluVkContext.DepthFormat;
            infoChannels = 4;
            break;
    }
    if (colorFormat != VK_FORMAT_UNDEFINED) {
        TOwningPointer<ImageInfo> imageInfo = ImageInfo::CreateEmpty(size.x, size.y, infoChannels);
        target.Image = mAppInfo->AppObjectManager->CreateObjectForThread<TextureImage>(lock,
            imageInfo,
            colorFormat,
            VK_IMAGE_TILING_OPTIMAL,
            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
            &mPluVkContext
        );
        target.View = mAppInfo->AppObjectManager->CreateObjectForThread<TextureView>(lock,
            target.Image.GetRaw(),
            &mPluVkContext
        );
        TransitionImageLayout(*target.Image->GetVulkanImage(), colorFormat, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, &mPluVkContext);
    }
    if (depthFormat != VK_FORMAT_UNDEFINED) {
        TOwningPointer<ImageInfo> imageInfo = ImageInfo::CreateEmpty(size.x, size.y);
        target.DepthImage = mAppInfo->AppObjectManager->CreateObjectForThread<TextureImage>(lock,
            imageInfo,
            depthFormat,
            VK_IMAGE_TILING_OPTIMAL,
            VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
            &mPluVkContext
        );
        TextureViewCreateInfo viewCi;
        viewCi.Aspect = TextureViewAspect::Depth;
        //if (target.CanBeSampled) viewCi.Swizzle = TextureViewSwizzle::AllFromR;
        target.DepthView = mAppInfo->AppObjectManager->CreateObjectForThread<TextureView>(lock,
            target.DepthImage.GetRaw(),
            &mPluVkContext,
            viewCi
        );
        TransitionImageLayout(*target.DepthImage->GetVulkanImage(), depthFormat, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, &mPluVkContext, true);
    }
    if (target.CanBeSampled) {
        if (target.HasColor()) {
            UInt64 idx;
            if (mTexturesFreeSlots.TryPopFront(idx)) {
                target.SampleTextureIdx = idx;
                UpdateDescriptorSet(idx, target.View);
            } else {
                PLU_CORE_ERROR("No slots left for textures!");
            }
        } else if (target.HasDepth()) {
            UInt64 idx;
            if (mTexturesFreeSlots.TryPopFront(idx)) {
                target.SampleTextureIdx = idx;
                UpdateDescriptorSet(idx, target.DepthView);
            } else {
                PLU_CORE_ERROR("No slots left for textures!");
            }
        }
    }
}

void Plu::VulkanGraphicsController::ResizeRenderTarget(PluUUID renderTargetUUID, int w, int h)
{
    if (!mRenderTargets.Contains(renderTargetUUID)) {
        PLU_CORE_ERROR("You dumbass! Provide a valid uuid for render target!");
        return;
    }
    mTargetsToResize.PushBack({renderTargetUUID, {w,h}});
}

void Plu::VulkanGraphicsController::ReleaseRenderTarget(PluUUID renderTargetUUID)
{
    RenderTargetVkImpl target;
    if (!mRenderTargets.Find(renderTargetUUID, target)) return;
    mRenderTargets.Remove(renderTargetUUID);
    mTargetsToDestroy.PushBack({0, target});
}

Plu::TUsePointer<Plu::TextureView> Plu::VulkanGraphicsController::CreatePreviewView(
    const TUsePointer<TextureImage>& image, TextureViewAspect aspect, TextureViewSwizzle swizzle)
{
    ThreadObjectCreationContext ctx(GetMainThreadId());
    ThreadCreationLock lock(ctx);
    TextureViewCreateInfo viewCi;
    viewCi.Aspect = aspect;
    viewCi.Swizzle = swizzle;
    return mAppInfo->AppObjectManager->CreateObjectForThread<TextureView>(lock, image.GetRaw(), &mPluVkContext, viewCi);
}

ImTextureID Plu::VulkanGraphicsController::GetImGuiTexture(PluUUIDType renderTarget, ColorChannel channel)
{
    RenderTargetVkImpl impl;
    if (!mRenderTargets.Find(renderTarget, impl)) {
        PLU_CORE_ERROR("Invalid Render Target UUID!");
        return ImTextureID_Invalid;
    }
    TUsePointer<TextureView> view = impl.View;
    if (!impl.HasColor()) {
        if (!impl.DepthViewImGui) {
            impl.DepthViewImGui = CreatePreviewView(impl.DepthImage, TextureViewAspect::Depth, TextureViewSwizzle::AllFromR);
            mRenderTargets.InsertOrAssign(renderTarget, impl);
        }
        view = impl.DepthViewImGui;
    } else if (channel != ColorChannel::RGB) {
        constexpr TextureViewSwizzle swizzles[] = {TextureViewSwizzle::AllFromR, TextureViewSwizzle::AllFromG, TextureViewSwizzle::AllFromB};
        const UInt32 index = static_cast<UInt32>(channel) - static_cast<UInt32>(ColorChannel::R);
        if (!impl.ChannelViewsImGui[index]) {
            impl.ChannelViewsImGui[index] = CreatePreviewView(impl.Image, TextureViewAspect::Color, swizzles[index]);
            mRenderTargets.InsertOrAssign(renderTarget, impl);
        }
        view = impl.ChannelViewsImGui[index];
    }
    return mImGuiRendererBackend->CreateTextureForImGui(*view->GetVulkanImageView());
}
ImTextureID Plu::VulkanGraphicsController::GetImGuiTextureForTexture(PluUUIDType textureUuid, ColorChannel channel)
{
    TextureVkItems items;
    if (!mTextures.Find(textureUuid, items)) {
        PLU_CORE_ERROR("Invalid Texture UUID!");
        return ImTextureID_Invalid;
    }
    TUsePointer<TextureView> view = items.View;
    if (channel != ColorChannel::RGB) {
        constexpr TextureViewSwizzle swizzles[] = {TextureViewSwizzle::AllFromR, TextureViewSwizzle::AllFromG, TextureViewSwizzle::AllFromB};
        const UInt32 index = static_cast<UInt32>(channel) - static_cast<UInt32>(ColorChannel::R);
        if (!items.ChannelViewsImGui[index]) {
            items.ChannelViewsImGui[index] = CreatePreviewView(items.Image, TextureViewAspect::Color, swizzles[index]);
            mTextures.InsertOrAssign(textureUuid, items);
        }
        view = items.ChannelViewsImGui[index];
    }
    return mImGuiRendererBackend->CreateTextureForImGui(*view->GetVulkanImageView());
}

void Plu::VulkanGraphicsController::DrawRenderTargetDepth(ImDrawList* drawList, PluUUIDType renderTarget,
    const Vec2& min, const Vec2& max, const Vec2& range)
{
    RenderTargetVkImpl impl;
    if (!mRenderTargets.Find(renderTarget, impl) || !impl.HasDepth()) {
        PLU_CORE_ERROR("Render target has no depth to draw!");
        return;
    }
    const TUsePointer<GraphicsPipeline> pipeline = FindPipeline(mDepthPreviewShaderUuid.load(), SwapchainImageFormat, VK_FORMAT_UNDEFINED);
    if (!pipeline) {
        // Does nothing when the shader is already on its way.
        TUsePointer<ShaderInfo> shaderInfo = mAppInfo->AppAssetManager->GetAssetData(EngineAssets::DepthPreview);
        if (shaderInfo) mAppInfo->AppShaderManager->LoadShader(shaderInfo, SpecialShader::DepthPreview);
        return;
    }
    mImGuiRendererBackend->DrawDepthImage(drawList, pipeline->GetPipeline(), *impl.DepthView->GetVulkanImageView(), min, max, range);
}

DynamicArray<Plu::RenderTargetUIInfo> Plu::VulkanGraphicsController::GetRenderTargetsInfo()
{
    PLU_PROFILE_SCOPE("VulkanGraphicsController::GetRenderTargetsInfo");
    DynamicArray<RenderTargetUIInfo> infos;
    mRenderTargets.ForEach([&infos](PluUUIDType uuid, RenderTargetVkImpl impl) {
        RenderTargetUIInfo info{};
        info.UUID = uuid;
        info.Name = impl.Name;
        info.Type = impl.Type;
        info.HasColor = impl.HasColor();
        info.HasDepth = impl.HasDepth();
        if (info.HasColor) {
            info.ColorFormat = GetFormatName(impl.Image->GetImageFormat());
            info.MemoryBytes += impl.Image->GetAllocationSize();
        }
        if (info.HasDepth) {
            info.DepthFormat = GetFormatName(impl.DepthImage->GetImageFormat());
            info.MemoryBytes += impl.DepthImage->GetAllocationSize();
        }
        const TUsePointer<TextureImage> sizeSource = info.HasColor ? impl.Image : impl.DepthImage;
        info.Size = IVec2(sizeSource->GetInfo()->GetWidth(), sizeSource->GetInfo()->GetHeight());
        infos.PushBack(info);
    });
    return infos;
}
IVec2 Plu::VulkanGraphicsController::GetRenderTargetSize(PluUUID uuid, bool depthAttachmentSize)
{
    RenderTargetVkImpl impl = mRenderTargets.FindOr(uuid, {});
    if (depthAttachmentSize) {
        if (impl.DepthImage) {
            return {impl.DepthImage->GetInfo()->GetWidth(), impl.DepthImage->GetInfo()->GetHeight()};
        }
    } else {
        if (impl.Image) {
            return {impl.Image->GetInfo()->GetWidth(), impl.Image->GetInfo()->GetHeight()};
        }
    }
    return {1,1}; //So the 0/0 devision would not fail
}

bool Plu::VulkanGraphicsController::IsMeshLoaded(TUsePointer<StaticMesh> staticMesh)
{
    return IsMeshLoaded(staticMesh->Uuid, false);
}

bool Plu::VulkanGraphicsController::IsMeshLoaded(TUsePointer<SkeletalMesh> skeletalMesh)
{
    return false;
}

bool Plu::VulkanGraphicsController::IsTextureLoaded(PluUUID uuid)
{
    return mTextures.Contains(uuid) || mTexturesInLoading.Contains(uuid);
}

Plu::PluUUID Plu::VulkanGraphicsController::LoadTexture(TUsePointer<ImageInfo> info)
{
    PluUUID uuid = info->Uuid;
    mTexturesInLoading.Insert(uuid);
    UInt64 idx;
    bool res = mTexturesFreeSlots.TryPopFront(idx);
    if (!res) {
        PLU_CORE_ERROR("No slots for textures left!");
        return 0;
    }

    mAppInfo->AppThreadPool->Run([info, this, uuid, idx]() {
        const ThreadObjectCreationContext ctx(GetMainThreadId());
        ThreadCreationLock lock(ctx);
        TextureVkItems items;
        VkFormat format = VK_FORMAT_UNDEFINED;
        HashMap<UInt32, VkFormat> formats = {
            {1, VK_FORMAT_R8_UNORM},
            {2, VK_FORMAT_R8G8_UNORM},
            {3, VK_FORMAT_R8G8B8A8_UNORM},
            {4, VK_FORMAT_R8G8B8A8_UNORM}
        };
        format = formats[info->GetChannels()];
        const TUsePointer<TextureImage> image = mAppInfo->AppObjectManager->CreateObjectForThread<TextureImage>(lock,
            info,
            format,
            VK_IMAGE_TILING_OPTIMAL,
            VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
            &mPluVkContext
        );
        TextureViewCreateInfo viewCI{};
        if (info->GetChannels() == 1) viewCI.Swizzle = TextureViewSwizzle::AllFromR;
        if (info->GetChannels() == 2) viewCI.Swizzle = TextureViewSwizzle::RGreyGAlpha;
        TUsePointer<TextureView> view = mAppInfo->AppObjectManager->CreateObjectForThread<TextureView>(lock,
            image.GetRaw(),
            &mPluVkContext,
            viewCI
        );
        items.Image = image;
        items.View = view;
        items.IsRenderTarget = false;
        items.Index = static_cast<Int64>(idx);
        mTextures.Insert(uuid, items);
        mTexturesInLoading.Remove(uuid);
        UpdateDescriptorSet(idx, view);
        PLU_CORE_TRACE("Texture Loaded! UUID {}", uuid.toString());
    }, ETaskPrority::BACKGROUND);

    return uuid;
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
    // A panel can request a view and release its target within the same frame (closing a viewport).
    if (!mRenderTargets.Find(renderView->TargetID, targetImpl)) return;

    TUsePointer<TextureImage> colorImage = targetImpl.Image;
    TUsePointer<TextureView> colorView = targetImpl.View;

    TUsePointer<TextureImage> depthImage = targetImpl.DepthImage;
    TUsePointer<TextureView> depthView = targetImpl.DepthView;

    bool hasColor = colorImage && colorView;
    bool hasDepth = depthImage && depthView;

    if ((!hasColor && !hasDepth )) {
        PLU_CORE_ERROR("Invalid Image for Rendering!");
        PLU_DEBUGBREAK();
        return;
    }

    if (hasColor) {
        image = colorImage;
        view = colorView;
    } else if (hasDepth) {
        image = depthImage;
        view = depthView;
    }

    if (!renderView->View.ProjectionCalculated) {
        renderView->View.CalculateProjectionMatrix({image->GetInfo()->GetWidth(), image->GetInfo()->GetHeight()});
        renderView->View.Projection[1][1] *= -1;
    }

    DynamicArray<VkImageMemoryBarrier2> outputBarriers{};

    if (hasColor) {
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
        outputBarriers.PushBack(colorAttachmentBarrier);
    }

    if (hasDepth) {
        VkImageMemoryBarrier2 depthAttachmentBarrier{};
        depthAttachmentBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
        depthAttachmentBarrier.srcStageMask = VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
        depthAttachmentBarrier.srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        depthAttachmentBarrier.dstStageMask = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT;
        depthAttachmentBarrier.dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        depthAttachmentBarrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        depthAttachmentBarrier.newLayout = VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL;
        depthAttachmentBarrier.image = *targetImpl.DepthImage->GetVulkanImage();
        depthAttachmentBarrier.subresourceRange = {.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT, .levelCount = 1, .layerCount = 1 };
        outputBarriers.PushBack(depthAttachmentBarrier);
    }

    VkDependencyInfo barrierDependencyInfo{};
    barrierDependencyInfo.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    barrierDependencyInfo.imageMemoryBarrierCount = outputBarriers.Size();
    barrierDependencyInfo.pImageMemoryBarriers = outputBarriers.Data();
    vkCmdPipelineBarrier2(mCommandBuffers[mCurrentFrame], &barrierDependencyInfo);

    Vec3 backColor = Vec3(0,0,0);
    VkClearValue clearColor = {backColor.r, backColor.g, backColor.b, 1.0f};

    VkRenderingAttachmentInfo colorAttachment{};
    if (hasColor) {
        colorAttachment.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        colorAttachment.imageView = *view->GetVulkanImageView();
        colorAttachment.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        colorAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        colorAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        colorAttachment.clearValue = clearColor;
    }

    VkRenderingAttachmentInfo depthAttachment{};
    if (hasDepth) {
        VkClearValue depthClear;
        depthClear.depthStencil = {.depth = 1.0f, .stencil = 0};
        depthAttachment.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        depthAttachment.imageView = *targetImpl.DepthView->GetVulkanImageView();
        depthAttachment.imageLayout = VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL;
        depthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        depthAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        depthAttachment.clearValue = depthClear;
    }

    VkRenderingInfo renderingInfo{};
    renderingInfo.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
    renderingInfo.renderArea = {{0, 0}, {image->GetInfo()->GetWidth(),image->GetInfo()->GetHeight()}};
    renderingInfo.layerCount = 1;
    if (hasColor) {
        renderingInfo.colorAttachmentCount = 1;
        renderingInfo.pColorAttachments = &colorAttachment;
    } else {
        renderingInfo.colorAttachmentCount = 0;
    }
    if (hasDepth) {
        renderingInfo.pDepthAttachment = &depthAttachment;
    }

    vkCmdBeginRendering(mCommandBuffers[mCurrentFrame], &renderingInfo);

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
    frameData.CameraLocation = renderView->View.CameraLocation;
    frameData.Time = 0;
    frameData.TimeF = 0.0f;
    frameData.HasDirLight = renderView->DirLightPresent;
    frameData.DirLightDirection = renderView->DirLightDirection;
    frameData.DirLightColor = renderView->DirLightColor;
    frameData.DirLightMatrix = renderView->DirLightMatrix;
    TUsePointer<PushConstantsBuffer<ShaderFrameData>> viewDataBuffer = AcquireViewDataBuffer();
    viewDataBuffer->CopyToBuffer(&frameData);
    TUsePointer<GraphicsPipeline> lastPipeline;
    const VkFormat colorFormat = hasColor ? colorImage->GetImageFormat() : VK_FORMAT_UNDEFINED;
    const VkFormat depthFormat = hasDepth ? depthImage->GetImageFormat() : VK_FORMAT_UNDEFINED;
    const TUsePointer<GraphicsPipeline> purplePipeline = FindPipeline(mPurpleShaderUuid.load(), colorFormat, depthFormat);
    const TUsePointer<GraphicsPipeline> normalDebugPipeline = FindPipeline(mNormalDebugShaderUuid.load(), colorFormat, depthFormat);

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

        if (!indexBuffer || !vertexBuffer) {
            continue;
        }

        TUsePointer<MaterialInfo> material = mAppInfo->AppAssetManager->GetAssetData(opaqueItem->Material);
        const bool hasMaterialShader = material && material->MaterialShader;
        const PluUUID shaderUuid = hasMaterialShader ? material->MaterialShader->Uuid : PluUUID(0);
        TUsePointer<GraphicsPipeline> pipelineToUse;
        if (renderView->Visualize == VisualizeMode::NOTHING) {
            const bool canUseMaterialShader = hasMaterialShader && material->MaterialShader->ParametersLoaded;
            if (canUseMaterialShader) {
                pipelineToUse = FindPipeline(shaderUuid, colorFormat, depthFormat);
            }
        } else if (renderView->Visualize == VisualizeMode::NORMALS) {
            pipelineToUse = normalDebugPipeline;
        }
        if (!pipelineToUse) {
            pipelineToUse = purplePipeline;
        }
        if (!pipelineToUse) {
            continue;
        }

        if (!lastPipeline || lastPipeline != pipelineToUse) {
            vkCmdBindPipeline(mCommandBuffers[mCurrentFrame], VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineToUse->GetPipeline());
            lastPipeline = pipelineToUse;
        }

        VkDeviceAddress paramBufferAddress = NULL;
        UInt64 bufferSize = hasMaterialShader ? mAppInfo->AppShaderManager->GetBufferSizeForShader(shaderUuid) : 0;
        if (bufferSize > 0 && !mMaterialsThatUpdated[shaderUuid].Contains(material->Uuid)) {
            mMaterialsThatUpdated[shaderUuid].Insert(material->Uuid);
            for (int frameForBuffer = 0; frameForBuffer < FramesInFlight; frameForBuffer++) {
                TOwningPointer<Buffer<char>> buffer = CreateOwning<Buffer<char>>(
                    VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                    VMA_ALLOCATION_CREATE_MAPPED_BIT | VMA_ALLOCATION_CREATE_HOST_ACCESS_ALLOW_TRANSFER_INSTEAD_BIT | VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT,
                    bufferSize,
                    &mPluVkContext
                );
                mMaterialBuffers[frameForBuffer].Insert(material->Uuid, buffer);
            }
        }
        if (hasMaterialShader && mMaterialBuffers[mCurrentFrame].Contains(opaqueItem->Material)) {
            TUsePointer<Buffer<char>> buffer = mMaterialBuffers[mCurrentFrame][opaqueItem->Material];
            if (buffer) {
                char* bufferMem = static_cast<char *>(buffer->GetMappedMemory());
                for (const MaterialParameter& param: material->Parameters) {

                    if (param.ShaderParam.IsEngineParameter()) {
                        if (param.ShaderParam.Name == "DirLightShadowMap" && renderView->DirLightPresent) {
                            RenderTargetVkImpl dirLightRt = mRenderTargets.FindOr(renderView->DirLightTargetID, {});
                            WriteMaterialParameter(bufferMem, buffer->GetSizeInBytes(), param, dirLightRt.SampleTextureIdx);
                        }
                        continue;
                    }

                    if (param.ShaderParam.IsTextureParam()) {
                        UInt64 *idxPtr = static_cast<UInt64 *>(param.Data);
                        if (*idxPtr == 0) {
                            WriteMaterialParameter(bufferMem, buffer->GetSizeInBytes(), param, 0);
                            continue;
                        }
                        if (!IsTextureLoaded(*idxPtr)) {
                            TUsePointer<IAssetData> data = mAppInfo->AppAssetManager->GetAssetData(*idxPtr);
                            if (data) {
                                LoadTexture(DynamicCast<ImageInfo>(data));
                            }
                        }
                        UInt32 textureIdx = 0;
                        if ( mTextures.Contains(*idxPtr)) {
                            TextureVkItems items{};
                            mTextures.Find(*idxPtr, items);
                            textureIdx = items.Index;
                        }
                        WriteMaterialParameter(bufferMem, buffer->GetSizeInBytes(), param, textureIdx);
                    } else {
                        WriteMaterialParameter(bufferMem, buffer->GetSizeInBytes(), param, 0);
                    }
                }
                paramBufferAddress = buffer->GetAddress();
            }
        }

        VkDeviceSize offsets[] = {0};
        vkCmdBindDescriptorSets(mCommandBuffers[mCurrentFrame], VK_PIPELINE_BIND_POINT_GRAPHICS, mPluVkContext.PipelineLayout, 0,1,&mDescriptorSet,0, nullptr);
        vkCmdBindVertexBuffers(mCommandBuffers[mCurrentFrame], 0,1,vertexBuffer->GetVulkanBuffer(), offsets);
        vkCmdBindIndexBuffer(mCommandBuffers[mCurrentFrame], *indexBuffer->GetVulkanBuffer(), 0 , VK_INDEX_TYPE_UINT32);

        PushConstants pc{};
        pc.ModelMatrix = renderView->Instances[opaqueItem->FirstInstance];
        pc.FrameData = viewDataBuffer->GetAddress();
        pc.ShaderParameters = paramBufferAddress;

        vkCmdPushConstants(mCommandBuffers[mCurrentFrame], mPluVkContext.PipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);

        vkCmdDrawIndexed(mCommandBuffers[mCurrentFrame], static_cast<UInt32>(indexBuffer->GetElementCount()), 1, 0, 0, 0);
    }

    vkCmdEndRendering(mCommandBuffers[mCurrentFrame]);

    DynamicArray<VkImageMemoryBarrier2> sampledBarriers{};
    if (hasColor) {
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
        sampledBarriers.PushBack(barrierPresent);
    }

    if (hasDepth) {
        VkImageMemoryBarrier2 depthSampledBarrier{};
        depthSampledBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
        depthSampledBarrier.srcStageMask = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
        depthSampledBarrier.srcAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        depthSampledBarrier.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        depthSampledBarrier.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
        depthSampledBarrier.oldLayout = VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL;
        depthSampledBarrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        depthSampledBarrier.image = *depthImage->GetVulkanImage();
        depthSampledBarrier.subresourceRange = {.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT, .levelCount = 1, .layerCount = 1 };
        sampledBarriers.PushBack(depthSampledBarrier);
    }

    VkDependencyInfo barrierPresentDependencyInfo{};
    barrierPresentDependencyInfo.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    barrierPresentDependencyInfo.imageMemoryBarrierCount = sampledBarriers.Size();
    barrierPresentDependencyInfo.pImageMemoryBarriers = sampledBarriers.Data();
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

        FindDepthFormat();

        CreateDescriptorPool();
        CreateDescriptorSetLayout();
        AllocateDescriptorSet();

        CreatePipelineLayout();
        CreateDepthPreviewPipelineLayout();

        CreateCommandPool();
        AllocateCommandBuffers();
        CreateFences();

        CreateSampler();

        PLU_CORE_INFO("VkAPI Initialized Vulkan Graphics API");
        mIsReadyToRender.store(true);
    });

    mAppInfo->AppShaderManager->SubscribeToEvent("MaterialParametersLoaded", [this](void* data) {
        UInt64* uuidPtr = static_cast<UInt64 *>(data);
        mMaterialsThatUpdated.Remove(*uuidPtr);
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
    // if (mPluVkContext.GraphicsPipeline) {
    //     vkCmdBindPipeline(mCommandBuffers[mCurrentFrame], VK_PIPELINE_BIND_POINT_GRAPHICS, mPluVkContext.GraphicsPipeline);
    // }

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
    RenderTargetVkImpl oldTarget;
    if (!mRenderTargets.Find(uuid, oldTarget)) {
        PLU_CORE_ERROR("Something went seriously wrong!");
        return;
    }
    mTargetsToDestroy.PushBack({0, oldTarget});
    RenderTargetVkImpl newTarget;
    newTarget.Uuid = uuid;
    newTarget.Name = oldTarget.Name;
    newTarget.Type = oldTarget.Type;
    newTarget.CanBeSampled = oldTarget.CanBeSampled;
    CreateRenderTargetImages(newTarget, size);
    mRenderTargets.InsertOrAssign(uuid, newTarget);
}

void Plu::VulkanGraphicsController::DestroyRenderTarget(RenderTargetVkImpl rtVkImpl) {
    const auto destroyView = [this](const TUsePointer<TextureView>& view) {
        if (!view) return;
        // On shutdown the ImGui backend is already gone, together with its descriptors.
        if (mImGuiRendererBackend) mImGuiRendererBackend->DestroyTextureForImGui(*view->GetVulkanImageView());
        mAppInfo->AppObjectManager->DestroyObject(view->GetObjectHandle());
    };
    destroyView(rtVkImpl.View);
    destroyView(rtVkImpl.DepthView);
    destroyView(rtVkImpl.DepthViewImGui);
    for (const TUsePointer<TextureView>& view : rtVkImpl.ChannelViewsImGui) destroyView(view);
    if (rtVkImpl.Image) mAppInfo->AppObjectManager->DestroyObject(rtVkImpl.Image->GetObjectHandle());
    if (rtVkImpl.DepthImage) mAppInfo->AppObjectManager->DestroyObject(rtVkImpl.DepthImage->GetObjectHandle());
    if (rtVkImpl.SampleTextureIdx != -1) {
        mTexturesFreeSlots.PushBack(rtVkImpl.SampleTextureIdx);
    }
}

bool Plu::VulkanGraphicsController::IsMeshLoaded(PluUUID uuid, bool skeletal)
{
    if (skeletal) {
        return false;
    } else {
        return mMeshesBuffers.Contains(uuid) || mMeshesInLoading.Contains(uuid);
    }
}

void Plu::VulkanGraphicsController::CollectRetiredShaders()
{
    Queue<ShaderToDestroy> pending;
    mShadersToDestroy.Drain(pending);
    ShaderToDestroy retired;
    while (pending.TryPopFront(retired)) {
        for (const GraphicsPipelineState& state : GetPipelineVariants(retired.Shader)) {
            TUsePointer<GraphicsPipeline> pipeline = mGraphicsPipelines.FindOr(state, nullptr);
            if (!pipeline) continue;
            retired.Pipelines.PushBack(pipeline);
            mGraphicsPipelines.Remove(state);
        }
        mRetiredShaders.PushBack(retired);
    }
}

void Plu::VulkanGraphicsController::DestroyRetiredShader(const ShaderToDestroy& retired)
{
    for (const TUsePointer<GraphicsPipeline>& pipeline : retired.Pipelines) {
        mAppInfo->AppObjectManager->DestroyObject(pipeline->GetObjectHandle());
    }
    if (retired.Shader) mAppInfo->AppObjectManager->DestroyObject(retired.Shader->GetObjectHandle());
}

void Plu::VulkanGraphicsController::UpdateRetiredShaders()
{
    PLU_PROFILE_SCOPE("VulkanGraphicsController::UpdateRetiredShaders");
    CollectRetiredShaders();
    mRetiredShaders.RemoveIf([this](ShaderToDestroy& retired) {
        retired.FramesPassed++;
        if (retired.FramesPassed <= FramesInFlight * 3) return false;
        DestroyRetiredShader(retired);
        return true;
    });
}

void Plu::VulkanGraphicsController::OnUpdate(float deltaTime)
{
    if (!mShaders.Contains(mPurpleShaderUuid.load())) return;
    std::lock_guard guardSwapchain(mSwapchainMutex);

    for (int i = 0; i < mTargetsToDestroy.Size(); i++) {
        mTargetsToDestroy[i].first++;
        if (mTargetsToDestroy[i].first > FramesInFlight + 2) {
            DestroyRenderTarget(mTargetsToDestroy[i].second);
            mTargetsToDestroy.RemoveAt(i);
        }
    }

    UpdateRetiredShaders();

    if (mIsReadyToRender.load()) {
        Queue<std::pair<PluUUIDType, IVec2>> targetsToResize;
        mTargetsToResize.Drain(targetsToResize);
        std::pair<PluUUIDType, IVec2> target;
        while (targetsToResize.TryPopFront(target)) {
            if (!mRenderTargets.Contains(target.first)) continue;
            ResizeRenderTargetImpl(target.first, target.second);
        }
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
    mViewsRecordedThisFrame = 0;

    HashMap<TUsePointer<SceneWorld>, DynamicArray<std::pair<UInt64, CameraView>>>* viewsToRender = mAppInfo->AppScenesManager->GetViewsToRender();
    for (std::pair<const TUsePointer<SceneWorld>, DynamicArray<std::pair<UInt64, CameraView>>> scene: *viewsToRender) {
        if (!scene.first.IsValid()) continue;
        mSceneRenderer->RenderScene(scene.first, &scene.second, deltaTime);
    }
    mSceneRenderer->EndFrame();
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

    mRenderTargets.ForEach([this](UInt64 idx, RenderTargetVkImpl target) {
        DestroyRenderTarget(target);
    });
    mRenderTargets.Clear();
    for (const std::pair<UInt8, RenderTargetVkImpl>& retiredTarget : mTargetsToDestroy) {
        DestroyRenderTarget(retiredTarget.second);
    }
    mTargetsToDestroy.Clear();

    CollectRetiredShaders();
    for (const ShaderToDestroy& retired : mRetiredShaders) {
        DestroyRetiredShader(retired);
    }
    mRetiredShaders.Clear();

    CleanupAfterWindow(mAppInfo->AppWindow);
    mShaders.ForEach([this](auto idx, const auto& shader) {
        mAppInfo->AppObjectManager->DestroyObject(shader->GetObjectHandle());
    });
    mMeshesBuffers.Clear();
    DestroyThreadCommandPools(&mPluVkContext);
    DestroyDebugMessenger();
}
