#include "vulkan_bake.hpp"

#include "vulkan_context.hpp"

#include <algorithm>
#include <array>
#include <stdexcept>

namespace vk {
namespace {

void transition(VkCommandBuffer commands, VkImage image, VkImageSubresourceRange range,
                VkImageLayout oldLayout, VkImageLayout newLayout,
                VkPipelineStageFlags source, VkPipelineStageFlags destination,
                VkAccessFlags sourceAccess, VkAccessFlags destinationAccess) {
    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = oldLayout;
    barrier.newLayout = newLayout;
    barrier.srcAccessMask = sourceAccess;
    barrier.dstAccessMask = destinationAccess;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange = range;
    vkCmdPipelineBarrier(commands, source, destination, 0, 0, nullptr, 0, nullptr, 1, &barrier);
}

}

BakeTarget::BakeTarget(const Context& context, VkExtent2D extent, std::uint32_t layers, std::uint32_t mips)
    : context_(context), extent_(extent), layers_(layers), mips_(mips) {}

std::unique_ptr<BakeTarget> BakeTarget::create(const Context& context, std::uint32_t size,
    std::uint32_t layers, std::uint32_t mips, std::span<const VkFormat> formats, VkImageViewType type, VkFormat depthFormat) {
    return create(context, VkExtent2D{size, size}, layers, mips, formats, type, depthFormat);
}

std::unique_ptr<BakeTarget> BakeTarget::create(const Context& context, VkExtent2D extent,
    std::uint32_t layers, std::uint32_t mips, std::span<const VkFormat> formats, VkImageViewType type, VkFormat depthFormat) {
    if (!extent.width || !extent.height || !layers || !mips || formats.empty())
        throw std::invalid_argument("Invalid Vulkan bake dimensions");
    std::unique_ptr<BakeTarget> result(new BakeTarget(context, extent, layers, mips));
    result->initialize(formats, type, depthFormat);
    return result;
}

BakeTarget::~BakeTarget() {
    const auto device = context_.device();
    for (auto frame : framebuffers_) if (frame) vkDestroyFramebuffer(device, frame, nullptr);
    if (renderPass_) vkDestroyRenderPass(device, renderPass_, nullptr);
    const auto destroy = [&](const Image& image) {
        for (auto layer : image.layers) if (layer) vkDestroyImageView(device, layer, nullptr);
        if (image.sampled) vkDestroyImageView(device, image.sampled, nullptr);
        if (image.image) vkDestroyImage(device, image.image, nullptr);
        if (image.memory) vkFreeMemory(device, image.memory, nullptr);
    };
    for (const auto& image : images_) destroy(image);
    destroy(depth_);
}

void BakeTarget::initialize(std::span<const VkFormat> formats, VkImageViewType type, VkFormat depthFormat) {
    const auto device = context_.device();
    const bool withDepth = depthFormat != VK_FORMAT_UNDEFINED;
    images_.resize(formats.size());
    std::vector<VkAttachmentDescription> attachments;
    std::vector<VkAttachmentReference> references;
    for (std::size_t i = 0; i < formats.size(); ++i) {
        auto& target = images_[i];
        VkImageCreateInfo image{};
        image.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        image.flags = type == VK_IMAGE_VIEW_TYPE_CUBE ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0;
        image.imageType = VK_IMAGE_TYPE_2D;
        image.format = formats[i];
        image.extent = {extent_.width, extent_.height, 1};
        image.mipLevels = mips_;
        image.arrayLayers = layers_;
        image.samples = VK_SAMPLE_COUNT_1_BIT;
        image.tiling = VK_IMAGE_TILING_OPTIMAL;
        image.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                      VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        require(vkCreateImage(device, &image, nullptr, &target.image), "vkCreateImage (bake)");

        VkMemoryRequirements requirements{};
        vkGetImageMemoryRequirements(device, target.image, &requirements);
        VkMemoryAllocateInfo memory{};
        memory.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        memory.allocationSize = requirements.size;
        memory.memoryTypeIndex = findMemoryType(context_.physicalDevice(), requirements.memoryTypeBits,
                                               VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        require(vkAllocateMemory(device, &memory, nullptr, &target.memory), "vkAllocateMemory (bake)");
        require(vkBindImageMemory(device, target.image, target.memory, 0), "vkBindImageMemory (bake)");

        VkImageViewCreateInfo view{};
        view.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        view.image = target.image;
        view.format = image.format;
        view.viewType = type;
        view.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, mips_, 0, layers_};
        require(vkCreateImageView(device, &view, nullptr, &target.sampled), "vkCreateImageView (baked texture)");
        view.viewType = VK_IMAGE_VIEW_TYPE_2D;
        view.subresourceRange.levelCount = view.subresourceRange.layerCount = 1;
        target.layers.resize(layers_);
        for (std::uint32_t layer = 0; layer < layers_; ++layer) {
            view.subresourceRange.baseArrayLayer = layer;
            require(vkCreateImageView(device, &view, nullptr, &target.layers[layer]), "vkCreateImageView (bake layer)");
        }

        VkAttachmentDescription attachment{};
        attachment.format = image.format;
        attachment.samples = VK_SAMPLE_COUNT_1_BIT;
        attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        attachment.finalLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        attachments.push_back(attachment);
        references.push_back({std::uint32_t(i), VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL});
    }

    const VkAttachmentReference depthRef{std::uint32_t(attachments.size()), VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    if (withDepth) {
        createDepth(depthFormat);
        VkAttachmentDescription attachment{};
        attachment.format = depthFormat;
        attachment.samples = VK_SAMPLE_COUNT_1_BIT;
        attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        attachment.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        attachments.push_back(attachment);
    }

    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = std::uint32_t(references.size());
    subpass.pColorAttachments = references.data();
    subpass.pDepthStencilAttachment = withDepth ? &depthRef : nullptr;
    constexpr auto depthStages = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    const std::array<VkSubpassDependency, 3> dependencies{{
        {VK_SUBPASS_EXTERNAL, 0, depthStages, depthStages,
         VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, 0},
        {0, VK_SUBPASS_EXTERNAL, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
         VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT, 0},
        {0, VK_SUBPASS_EXTERNAL, depthStages, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
         VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, 0}
    }};
    VkRenderPassCreateInfo pass{};
    pass.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    pass.attachmentCount = std::uint32_t(attachments.size());
    pass.pAttachments = attachments.data();
    pass.subpassCount = 1;
    pass.pSubpasses = &subpass;
    pass.dependencyCount = std::uint32_t(dependencies.size());
    pass.pDependencies = dependencies.data();
    require(vkCreateRenderPass(device, &pass, nullptr, &renderPass_), "vkCreateRenderPass (bake)");

    framebuffers_.resize(layers_);
    std::vector<VkImageView> views(images_.size() + (withDepth ? 1 : 0));
    if (withDepth) views.back() = depth_.sampled;
    for (std::uint32_t layer = 0; layer < layers_; ++layer) {
        for (std::size_t i = 0; i < images_.size(); ++i) views[i] = images_[i].layers[layer];
        VkFramebufferCreateInfo frame{};
        frame.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        frame.renderPass = renderPass_;
        frame.attachmentCount = std::uint32_t(views.size());
        frame.pAttachments = views.data();
        frame.width = extent_.width;
        frame.height = extent_.height;
        frame.layers = 1;
        require(vkCreateFramebuffer(device, &frame, nullptr, &framebuffers_[layer]), "vkCreateFramebuffer (bake)");
    }
}

void BakeTarget::createDepth(VkFormat format) {
    const auto device = context_.device();
    VkImageCreateInfo image{};
    image.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    image.imageType = VK_IMAGE_TYPE_2D;
    image.format = format;
    image.extent = {extent_.width, extent_.height, 1};
    image.mipLevels = image.arrayLayers = 1;
    image.samples = VK_SAMPLE_COUNT_1_BIT;
    image.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    require(vkCreateImage(device, &image, nullptr, &depth_.image), "vkCreateImage (bake depth)");
    VkMemoryRequirements requirements{};
    vkGetImageMemoryRequirements(device, depth_.image, &requirements);
    VkMemoryAllocateInfo memory{};
    memory.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    memory.allocationSize = requirements.size;
    memory.memoryTypeIndex = findMemoryType(context_.physicalDevice(), requirements.memoryTypeBits,
                                           VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    require(vkAllocateMemory(device, &memory, nullptr, &depth_.memory), "vkAllocateMemory (bake depth)");
    require(vkBindImageMemory(device, depth_.image, depth_.memory, 0), "vkBindImageMemory (bake depth)");
    VkImageViewCreateInfo view{};
    view.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view.image = depth_.image;
    view.format = image.format;
    view.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
    require(vkCreateImageView(device, &view, nullptr, &depth_.sampled), "vkCreateImageView (bake depth)");
}

void BakeTarget::record(VkCommandBuffer commands,
                        const std::function<void(VkCommandBuffer, std::uint32_t)>& draw) const {
    std::vector<VkClearValue> clears(images_.size() + (depth_.image ? 1 : 0));
    if (depth_.image) clears.back().depthStencil = {0.0f, 0};
    for (std::uint32_t layer = 0; layer < layers_; ++layer) {
        beginLayer(commands, layer, clears);
        try {
            draw(commands, layer);
        } catch (...) {
            vkCmdEndRenderPass(commands);
            throw;
        }
        vkCmdEndRenderPass(commands);
    }
    for (const auto& image : images_) generateMips(commands, image.image);
}

void BakeTarget::beginLayer(VkCommandBuffer commands, std::uint32_t layer,
                            std::span<const VkClearValue> clears) const {
    VkRenderPassBeginInfo pass{};
    pass.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    pass.renderPass = renderPass_;
    pass.framebuffer = framebuffers_[layer];
    pass.renderArea.extent = extent();
    pass.clearValueCount = std::uint32_t(clears.size());
    pass.pClearValues = clears.data();
    vkCmdBeginRenderPass(commands, &pass, VK_SUBPASS_CONTENTS_INLINE);
}

bool BakeTarget::recordSparse(VkCommandBuffer commands, bool clearIfEmpty,
                              const std::function<void(const std::function<void()>&)>& draw) const {
    if (layers_ != 1 || mips_ != 1) throw std::logic_error("Sparse pass requires one layer and one mip");
    bool active = false;
    const auto begin = [&] {
        if (active) return;
        std::vector<VkClearValue> clears(images_.size() + (depth_.image ? 1 : 0));
        beginLayer(commands, 0, clears);
        active = true;
    };
    try {
        draw(begin);
    } catch (...) {
        if (active) vkCmdEndRenderPass(commands);
        throw;
    }
    const bool drew = active;
    if (clearIfEmpty) begin();
    if (active) {
        vkCmdEndRenderPass(commands);
        for (const auto& image : images_) generateMips(commands, image.image);
    }
    return drew;
}

void BakeTarget::generateMips(VkCommandBuffer commands, VkImage image) const {
    for (std::uint32_t level = 1; level < mips_; ++level) {
        const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, level, 1, 0, layers_};
        transition(commands, image, range, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                   VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, VK_ACCESS_TRANSFER_WRITE_BIT);

        VkImageBlit blit{};
        blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level - 1, 0, layers_};
        blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level, 0, layers_};
        const auto dimensions = [&](unsigned mip) {
            return VkOffset3D{int(std::max(1u, extent_.width >> mip)),
                              int(std::max(1u, extent_.height >> mip)), 1};
        };
        blit.srcOffsets[1] = dimensions(level - 1);
        blit.dstOffsets[1] = dimensions(level);
        vkCmdBlitImage(commands, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, image,
                       VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);
        transition(commands, image, range, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                   VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                   VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT);
    }
    const VkImageSubresourceRange all{VK_IMAGE_ASPECT_COLOR_BIT, 0, mips_, 0, layers_};
    transition(commands, image, all, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
               VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
               VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT |
               VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
}

void BakeTarget::upload(VkCommandBuffer commands, VkBuffer source) const {
    const auto image = images_.front().image;
    const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, layers_};
    transition(commands, image, range, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
               VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, VK_ACCESS_TRANSFER_WRITE_BIT);
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, layers_};
    copy.imageExtent = {extent_.width, extent_.height, 1};
    vkCmdCopyBufferToImage(commands, source, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
    transition(commands, image, range, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
               VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
               VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT);
    generateMips(commands, image);
}

void BakeTarget::read(VkCommandBuffer commands, std::uint32_t level, VkBuffer destination) const {
    const auto image = images_.front().image;
    const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, level, 1, 0, layers_};
    transition(commands, image, range, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
               VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
               VK_ACCESS_MEMORY_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_READ_BIT);
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level, 0, layers_};
    copy.imageExtent = {std::max(1u, extent_.width >> level), std::max(1u, extent_.height >> level), 1};
    vkCmdCopyImageToBuffer(commands, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, destination, 1, &copy);
    transition(commands, image, range, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
               VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
               VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT);
    VkMemoryBarrier host{};
    host.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    host.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    host.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT,
                         0, 1, &host, 0, nullptr, 0, nullptr);
}

void submitImmediate(const Context& context, const std::function<void(VkCommandBuffer)>& record) {
    struct Commands {
        VkDevice device;
        VkCommandPool pool = VK_NULL_HANDLE;
        ~Commands() { if (pool) vkDestroyCommandPool(device, pool, nullptr); }
    } batch{context.device()};
    VkCommandPoolCreateInfo pool{};
    pool.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    pool.queueFamilyIndex = context.queueFamily();
    require(vkCreateCommandPool(batch.device, &pool, nullptr, &batch.pool), "vkCreateCommandPool (bake)");
    VkCommandBufferAllocateInfo allocation{};
    allocation.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocation.commandPool = batch.pool;
    allocation.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocation.commandBufferCount = 1;
    VkCommandBuffer commands = VK_NULL_HANDLE;
    require(vkAllocateCommandBuffers(batch.device, &allocation, &commands), "vkAllocateCommandBuffers (bake)");
    VkCommandBufferBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    require(vkBeginCommandBuffer(commands, &begin), "vkBeginCommandBuffer (bake)");
    try {
        record(commands);
    } catch (...) {
        vkEndCommandBuffer(commands);
        throw;
    }
    require(vkEndCommandBuffer(commands), "vkEndCommandBuffer (bake)");
    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &commands;
    const std::lock_guard lock(context.startupQueue);
    require(vkQueueSubmit(context.queue(), 1, &submit, VK_NULL_HANDLE), "vkQueueSubmit (bake)");
    require(vkQueueWaitIdle(context.queue()), "vkQueueWaitIdle (bake)");
}

}
