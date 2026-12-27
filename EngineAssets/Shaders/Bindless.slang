module Bindless;

[[vk_binding(0,0)]] __DynamicResource<__DynamicResourceKind.General> TextureHeap[];

export T getDescriptorFromHandle<T>(DescriptorHandle<T> handle) where T : IOpaqueDescriptor
{
    __target_switch
    {
    case spirv: return TextureHeap[((uint2)handle).x].asOpaqueDescriptor<T>();
    default:    return defaultGetDescriptorFromHandle(handle);
    }
}