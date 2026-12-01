//
// Created by Plutex on 11/17/26.
//

#include "PluEngine/Vulkan/Buffers/VertexBuffer.h"
#include "PluEngine/AssetTypes/StaticMesh/StaticMesh.h"

VkVertexInputBindingDescription Plu::GetBindingDescriptionForVertex()
{
    VkVertexInputBindingDescription bindingDescription{};
    bindingDescription.binding = 0;
    bindingDescription.stride = sizeof(Vertex);
    bindingDescription.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;

    return bindingDescription;
}

Plu::StaticArray<VkVertexInputAttributeDescription, 5> Plu::GetAttributeDescriptionsForVertex()
{
    return {{
        {0, 0, VK_FORMAT_R32G32B32_SFLOAT,         offsetof(Vertex, Position)},
        {1, 0, VK_FORMAT_A2B10G10R10_SNORM_PACK32, offsetof(Vertex, Normal)},
        {2, 0, VK_FORMAT_R16G16_UNORM,             offsetof(Vertex, UV)},
        {3, 0, VK_FORMAT_R8G8B8A8_UNORM,           offsetof(Vertex, Color)},
        {4, 0, VK_FORMAT_A2B10G10R10_SNORM_PACK32, offsetof(Vertex, Tangent)},
    }};
}

Plu::VertexBuffer::VertexBuffer(DynamicArray<Vertex> *verticies, PluVkContext* context)
: Buffer<Vertex>(VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
    0,
    verticies->Size(), context)
{
    TOwningPointer<Buffer> stagingBuffer = CreateOwning<Buffer>(
        VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT,
        verticies->Size(), context
    );

    stagingBuffer->UploadData(verticies);
    stagingBuffer->CopyBuffer(this);
    stagingBuffer = nullptr;
}

Plu::VertexBuffer::~VertexBuffer() = default;