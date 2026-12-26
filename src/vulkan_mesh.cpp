#include "vulkan_mesh.hpp"

#include "vulkan_buffer.hpp"

#include <algorithm>
#include <limits>
#include <span>
#include <stdexcept>

namespace vk {

PackedMesh::PackedMesh() = default;
PackedMesh::~PackedMesh() = default;

std::unique_ptr<PackedMesh> PackedMesh::create(const Context& context, const pack::Mesh& mesh) {
    auto result = allocate(context, mesh);
    if (!mesh.empty()) result->uploadRange(mesh, 0, mesh.bytes());
    return result;
}

std::unique_ptr<PackedMesh> PackedMesh::allocate(const Context& context, const pack::Mesh& mesh) {
    if (mesh.indices.size() > std::numeric_limits<std::uint32_t>::max()
        || mesh.groundIndices > mesh.surfaceIndices || mesh.surfaceIndices > mesh.opaqueIndices
        || mesh.opaqueIndices > mesh.indices.size() || mesh.translucentOffset > mesh.indices.size()
        || (!mesh.empty() && mesh.vertices.empty()))
        throw std::invalid_argument("Invalid Vulkan packed mesh");

    std::unique_ptr<PackedMesh> result(new PackedMesh);
    if (mesh.empty()) return result;

    result->count_ = static_cast<std::uint32_t>(mesh.indices.size());
    result->groundCount_ = static_cast<std::uint32_t>(mesh.groundIndices);
    result->surfaceCount_ = static_cast<std::uint32_t>(mesh.surfaceIndices);
    result->opaqueCount_ = static_cast<std::uint32_t>(mesh.opaqueIndices);
    result->translucentOffset_ = static_cast<std::uint32_t>(mesh.translucentOffset);
    result->indexOffset_ = mesh.vertices.size() * sizeof(PackedVertex);
    result->buffer_ = UploadBuffer::create(context, mesh.bytes(),
                                           VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
    return result;
}

void PackedMesh::uploadRange(const pack::Mesh& mesh, std::size_t from, std::size_t to) {
    if (from > to || to > mesh.bytes()) throw std::out_of_range("Vulkan packed mesh upload range");
    const auto vertices = std::as_bytes(std::span(mesh.vertices));
    const auto indices = std::as_bytes(std::span(mesh.indices));
    if (from < vertices.size()) {
        const auto end = std::min(vertices.size(), to);
        buffer_->write(vertices.subspan(from, end - from), from);
        from = end;
    }
    if (from < to) buffer_->write(indices.subspan(from - vertices.size(), to - from), from);
}

void PackedMesh::draw(VkCommandBuffer commands, std::uint32_t first, std::uint32_t count,
                      std::uint32_t instances, std::uint32_t firstInstance) const {
    if (first > count_ || count > count_ - first) throw std::out_of_range("Vulkan packed mesh draw range");
    if (count == 0) return;

    constexpr VkDeviceSize vertexOffset = 0;
    const auto buffer = buffer_->handle();
    vkCmdBindVertexBuffers(commands, kPackedBinding.binding, 1, &buffer, &vertexOffset);
    vkCmdBindIndexBuffer(commands, buffer, indexOffset_, VK_INDEX_TYPE_UINT32);
    vkCmdDrawIndexed(commands, count, instances, first, 0, firstInstance);
}

}
