#pragma once

#include <vulkan/vulkan.h>

#include <cstddef>
#include <memory>
#include <span>

namespace vk {

class Context;
class UploadBuffer;

class Texture2D {
public:

    static std::unique_ptr<Texture2D> create(const Context& context, VkExtent2D extent, VkFormat format);
    ~Texture2D();

    Texture2D(const Texture2D&) = delete;
    Texture2D& operator=(const Texture2D&) = delete;

    VkImageView view() const { return view_; }
    void upload(std::span<const std::byte> bytes);

    void recordUpload(VkCommandBuffer commands, const UploadBuffer& staging);

private:
    Texture2D(const Context& context, VkExtent2D extent, VkFormat format);
    void initialize();
    void transition(VkCommandBuffer commands, bool toTransfer) const;
    void copyFrom(VkCommandBuffer commands, VkBuffer staging) const;
    void checkUploadSize(std::size_t bytes) const;

    const Context& context_;
    VkExtent2D extent_;
    VkFormat format_;
    VkImage image_ = VK_NULL_HANDLE;
    VkDeviceMemory memory_ = VK_NULL_HANDLE;
    VkImageView view_ = VK_NULL_HANDLE;
    bool uploaded_ = false;
};

}
