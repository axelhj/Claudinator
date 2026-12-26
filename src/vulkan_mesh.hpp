#pragma once

#include "vertex_pack.hpp"

#include <vulkan/vulkan.h>

#include <array>
#include <cstddef>
#include <memory>

namespace vk {

class Context;
class UploadBuffer;

inline constexpr VkVertexInputBindingDescription kPackedBinding{0, sizeof(PackedVertex),
                                                              VK_VERTEX_INPUT_RATE_VERTEX};
inline constexpr std::array<VkVertexInputAttributeDescription, 5> kPackedAttributes{{
    {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(PackedVertex, pos)},
    {1, 0, VK_FORMAT_R32_UINT, offsetof(PackedVertex, normalMaterial)},
    {2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(PackedVertex, uv)},
    {3, 0, VK_FORMAT_B10G11R11_UFLOAT_PACK32, offsetof(PackedVertex, color)},
    {5, 0, VK_FORMAT_R32_UINT, offsetof(PackedVertex, windowId)}
}};

class PackedMesh {
public:

    static std::unique_ptr<PackedMesh> create(const Context& context, const pack::Mesh& mesh);
    static std::unique_ptr<PackedMesh> allocate(const Context& context, const pack::Mesh& mesh);
    void uploadRange(const pack::Mesh& mesh, std::size_t from, std::size_t to);
    ~PackedMesh();

    PackedMesh(const PackedMesh&) = delete;
    PackedMesh& operator=(const PackedMesh&) = delete;

    std::uint32_t groundCount() const { return groundCount_; }
    std::uint32_t surfaceCount() const { return surfaceCount_; }
    std::uint32_t count() const { return count_; }
    std::uint32_t opaqueCount() const { return opaqueCount_; }
    std::uint32_t translucentOffset() const { return translucentOffset_; }
    void draw(VkCommandBuffer commands, std::uint32_t first, std::uint32_t count,
              std::uint32_t instances = 1, std::uint32_t firstInstance = 0) const;

private:
    PackedMesh();

    std::unique_ptr<UploadBuffer> buffer_;
    VkDeviceSize indexOffset_ = 0;
    std::uint32_t groundCount_ = 0, surfaceCount_ = 0;
    std::uint32_t count_ = 0;
    std::uint32_t opaqueCount_ = 0;
    std::uint32_t translucentOffset_ = 0;
};

}
