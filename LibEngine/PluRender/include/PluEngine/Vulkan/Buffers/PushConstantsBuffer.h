//
// Created by Plutex on 11/19/26.
//

#ifndef VULKANTEST_PUSHCONSTANTSBUFFER_H
#define VULKANTEST_PUSHCONSTANTSBUFFER_H
#include "Buffer.h"
#include "PluEngine/Vulkan/CoreVk.h"

namespace Plu
{
    template<typename T>
    class PushConstantsBuffer : public Buffer<T>
    {
    public:
        PushConstantsBuffer(PluVkContext* context)
        : Buffer<T>(
            VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
            VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_HOST_ACCESS_ALLOW_TRANSFER_INSTEAD_BIT,
            1,
            context
        )
        {
        }
        ~PushConstantsBuffer() override = default;

        void CopyToBuffer(T* data) {
            void* mapped = this->MapBuffer();
            memcpy(mapped, data, this->GetSizeInBytes());
            this->UnmapBuffer();
            this->FlushBuffer();
        }
    };
}

#endif //VULKANTEST_PUSHCONSTANTSBUFFER_H
