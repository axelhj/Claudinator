#pragma once

#include <vulkan/vulkan.h>

#include <cstddef>
#include <memory>
#include <span>

namespace vk {

class Context;

class UploadBuffer {
public:
    // The device must outlive the buffer. Wait for in-flight reads before writing or destroying it.
    static std::unique_ptr<UploadBuffer> create(const Context& context, VkDeviceSize size,
                                                VkBufferUsageFlags usage);
    ~UploadBuffer();

    UploadBuffer(const UploadBuffer&) = delete;
    UploadBuffer& operator=(const UploadBuffer&) = delete;

    VkBuffer handle() const { return buffer_; }
    void write(std::span<const std::byte> bytes, VkDeviceSize offset = 0);
    std::span<const std::byte> view() const { return {mapped_, static_cast<std::size_t>(size_)}; }

private:
    explicit UploadBuffer(VkDevice device, VkDeviceSize size) : device_(device), size_(size) {}
    void initialize(VkPhysicalDevice physicalDevice, VkBufferUsageFlags usage);

    VkDevice device_;
    VkDeviceSize size_;
    VkBuffer buffer_ = VK_NULL_HANDLE;
    VkDeviceMemory memory_ = VK_NULL_HANDLE;
    std::byte* mapped_ = nullptr;
};

} // namespace vk
