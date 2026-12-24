#include "vulkan_texture.hpp"

#include "vulkan_buffer.hpp"
#include "vulkan_context.hpp"

#include <limits>
#include <stdexcept>

namespace vk {
namespace {

std::size_t texelBytes(VkFormat format) {
    switch (format) {
        case VK_FORMAT_R8_UNORM:
        case VK_FORMAT_R8_UINT: return 1;
        case VK_FORMAT_R16_UNORM:
        case VK_FORMAT_R16_UINT: return 2;
        case VK_FORMAT_R8G8B8A8_UNORM:
        case VK_FORMAT_R8G8B8A8_SRGB: return 4;
        case VK_FORMAT_R16G16B16A16_SFLOAT: return 8;
        default: throw std::invalid_argument("Unsupported Vulkan upload texture format");
    }
}

struct UploadCommands {
    explicit UploadCommands(VkDevice device) : device(device) {}
    ~UploadCommands() {
        if (fence) vkDestroyFence(device, fence, nullptr);
        if (pool) vkDestroyCommandPool(device, pool, nullptr);
    }

    VkDevice device;
    VkCommandPool pool = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;
};

} // namespace

Texture2D::Texture2D(const Context& context, VkExtent2D extent, VkFormat format)
    : context_(context), extent_(extent), format_(format) {}

std::unique_ptr<Texture2D> Texture2D::create(const Context& context, VkExtent2D extent, VkFormat format) {
    if (extent.width == 0 || extent.height == 0)
        throw std::invalid_argument("Vulkan upload texture extent must be positive");
    texelBytes(format);
    std::unique_ptr<Texture2D> texture(new Texture2D(context, extent, format));
    texture->initialize();
    return texture;
}

Texture2D::~Texture2D() {
    const auto device = context_.device();
    if (view_) vkDestroyImageView(device, view_, nullptr);
    if (image_) vkDestroyImage(device, image_, nullptr);
    if (memory_) vkFreeMemory(device, memory_, nullptr);
}

void Texture2D::initialize() {
    const auto device = context_.device();
    VkImageCreateInfo image{};
    image.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    image.imageType = VK_IMAGE_TYPE_2D;
    image.format = format_;
    image.extent = {extent_.width, extent_.height, 1};
    image.mipLevels = 1;
    image.arrayLayers = 1;
    image.samples = VK_SAMPLE_COUNT_1_BIT;
    image.tiling = VK_IMAGE_TILING_OPTIMAL;
    image.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    image.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    require(vkCreateImage(device, &image, nullptr, &image_), "vkCreateImage");

    VkMemoryRequirements requirements{};
    vkGetImageMemoryRequirements(device, image_, &requirements);
    VkMemoryAllocateInfo allocation{};
    allocation.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocation.allocationSize = requirements.size;
    allocation.memoryTypeIndex = findMemoryType(context_.physicalDevice(), requirements.memoryTypeBits,
                                                 VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    require(vkAllocateMemory(device, &allocation, nullptr, &memory_), "vkAllocateMemory");
    require(vkBindImageMemory(device, image_, memory_, 0), "vkBindImageMemory");

    VkImageViewCreateInfo view{};
    view.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view.image = image_;
    view.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view.format = format_;
    view.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    require(vkCreateImageView(device, &view, nullptr, &view_), "vkCreateImageView");
}

void Texture2D::transition(VkCommandBuffer commands, bool toTransfer) const {
    constexpr auto sampled = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    constexpr auto transfer = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    constexpr auto shaderStages = VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.srcAccessMask = toTransfer ? (uploaded_ ? VK_ACCESS_SHADER_READ_BIT : 0)
                                       : VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = toTransfer ? VK_ACCESS_TRANSFER_WRITE_BIT : VK_ACCESS_SHADER_READ_BIT;
    barrier.oldLayout = toTransfer ? (uploaded_ ? sampled : VK_IMAGE_LAYOUT_UNDEFINED) : transfer;
    barrier.newLayout = toTransfer ? transfer : sampled;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image_;
    barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    const VkPipelineStageFlags srcStage = toTransfer
        ? (uploaded_ ? shaderStages : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT)
        : VK_PIPELINE_STAGE_TRANSFER_BIT;
    const VkPipelineStageFlags dstStage = toTransfer ? VK_PIPELINE_STAGE_TRANSFER_BIT : shaderStages;
    vkCmdPipelineBarrier(commands, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &barrier);
}

void Texture2D::checkUploadSize(std::size_t bytes) const {
    const auto texels = VkDeviceSize(extent_.width) * extent_.height;
    if (bytes % texelBytes(format_) != 0 || bytes / texelBytes(format_) != texels)
        throw std::invalid_argument("Vulkan texture upload does not match the image size");
}

void Texture2D::copyFrom(VkCommandBuffer commands, VkBuffer staging) const {
    transition(commands, true);
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {extent_.width, extent_.height, 1};
    vkCmdCopyBufferToImage(commands, staging, image_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
    transition(commands, false);
}

void Texture2D::recordUpload(VkCommandBuffer commands, const UploadBuffer& staging) {
    checkUploadSize(staging.view().size());
    copyFrom(commands, staging.handle());
    uploaded_ = true;
}

void Texture2D::upload(std::span<const std::byte> bytes) {
    checkUploadSize(bytes.size());
    const auto device = context_.device();
    const auto staging = UploadBuffer::create(context_, bytes.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    staging->write(bytes);

    UploadCommands upload(device);
    VkCommandPoolCreateInfo pool{};
    pool.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    pool.queueFamilyIndex = context_.queueFamily();
    require(vkCreateCommandPool(device, &pool, nullptr, &upload.pool), "vkCreateCommandPool");

    VkCommandBufferAllocateInfo allocation{};
    allocation.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocation.commandPool = upload.pool;
    allocation.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocation.commandBufferCount = 1;
    VkCommandBuffer commands = VK_NULL_HANDLE;
    require(vkAllocateCommandBuffers(device, &allocation, &commands), "vkAllocateCommandBuffers");

    VkFenceCreateInfo fence{};
    fence.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    require(vkCreateFence(device, &fence, nullptr, &upload.fence), "vkCreateFence");
    VkCommandBufferBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    require(vkBeginCommandBuffer(commands, &begin), "vkBeginCommandBuffer");
    copyFrom(commands, staging->handle());
    require(vkEndCommandBuffer(commands), "vkEndCommandBuffer");

    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &commands;
    require(vkQueueSubmit(context_.queue(), 1, &submit, upload.fence), "vkQueueSubmit");
    require(vkWaitForFences(device, 1, &upload.fence, VK_TRUE, std::numeric_limits<std::uint64_t>::max()),
            "vkWaitForFences");
    uploaded_ = true;
}

} // namespace vk
