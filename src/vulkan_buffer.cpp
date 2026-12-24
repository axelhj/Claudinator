#include "vulkan_buffer.hpp"

#include "vulkan_context.hpp"

#include <cstring>
#include <stdexcept>

namespace vk {
std::unique_ptr<UploadBuffer> UploadBuffer::create(const Context& context, VkDeviceSize size,
                                                   VkBufferUsageFlags usage) {
    if (size == 0) throw std::invalid_argument("Vulkan buffer size must be positive");
    std::unique_ptr<UploadBuffer> buffer(new UploadBuffer(context.device(), size));
    buffer->initialize(context.physicalDevice(), usage);
    return buffer;
}

UploadBuffer::~UploadBuffer() {
    if (mapped_) vkUnmapMemory(device_, memory_);
    if (buffer_) vkDestroyBuffer(device_, buffer_, nullptr);
    if (memory_) vkFreeMemory(device_, memory_, nullptr);
}

void UploadBuffer::initialize(VkPhysicalDevice physicalDevice, VkBufferUsageFlags usage) {
    VkBufferCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    info.size = size_;
    info.usage = usage;
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    require(vkCreateBuffer(device_, &info, nullptr, &buffer_), "vkCreateBuffer");

    VkMemoryRequirements requirements{};
    vkGetBufferMemoryRequirements(device_, buffer_, &requirements);

    VkMemoryAllocateInfo allocation{};
    allocation.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocation.allocationSize = requirements.size;
    allocation.memoryTypeIndex = findMemoryType(physicalDevice, requirements.memoryTypeBits,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    require(vkAllocateMemory(device_, &allocation, nullptr, &memory_), "vkAllocateMemory");
    require(vkBindBufferMemory(device_, buffer_, memory_, 0), "vkBindBufferMemory");
    void* mapped = nullptr;
    require(vkMapMemory(device_, memory_, 0, VK_WHOLE_SIZE, 0, &mapped), "vkMapMemory");
    mapped_ = static_cast<std::byte*>(mapped);
}

void UploadBuffer::write(std::span<const std::byte> bytes, VkDeviceSize offset) {
    if (offset > size_ || bytes.size() > size_ - offset)
        throw std::out_of_range("Vulkan buffer upload exceeds its allocation");
    if (bytes.empty()) return;

    std::memcpy(mapped_ + offset, bytes.data(), bytes.size());
}

} // namespace vk
