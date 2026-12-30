#include "vulkan_scene_target.hpp"

#include "vulkan_context.hpp"

#include <array>
#include <stdexcept>

namespace vk {
namespace {

VkFormat chooseColorFormat(VkPhysicalDevice physicalDevice, VkFormat preferred) {
    constexpr auto required = VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT
                            | VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
    VkFormatProperties properties{};
    vkGetPhysicalDeviceFormatProperties(physicalDevice, preferred, &properties);
    return (properties.optimalTilingFeatures & required) == required ? preferred : VK_FORMAT_R16G16B16A16_SFLOAT;
}

VkFormat chooseDepthFormat(VkPhysicalDevice physicalDevice) {
    constexpr auto required = VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT
                            | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
    for (const auto format : {VK_FORMAT_D32_SFLOAT, VK_FORMAT_D16_UNORM}) {
        VkFormatProperties props{};
        vkGetPhysicalDeviceFormatProperties(physicalDevice, format, &props);
        if ((props.optimalTilingFeatures & required) == required) return format;
    }
    throw std::runtime_error("No sampled Vulkan depth attachment format");
}

}

std::unique_ptr<SceneTarget> SceneTarget::create(const Context& context, VkExtent2D extent, bool captureDepth,
                                                  VkFormat preferredColor) {
    if (extent.width == 0 || extent.height == 0)
        throw std::invalid_argument("Vulkan scene extent is empty");
    std::unique_ptr<SceneTarget> target(new SceneTarget(context.device(), extent));
    target->initialize(context, captureDepth, preferredColor);
    return target;
}

SceneTarget::~SceneTarget() {
    if (framebuffer_) vkDestroyFramebuffer(device_, framebuffer_, nullptr);
    if (overlayPass_) vkDestroyRenderPass(device_, overlayPass_, nullptr);
    if (renderPass_) vkDestroyRenderPass(device_, renderPass_, nullptr);
    for (const auto* attachment : {&color_, &depth_, &snapshot_, &coast_}) {
        if (attachment->view) vkDestroyImageView(device_, attachment->view, nullptr);
        if (attachment->image) vkDestroyImage(device_, attachment->image, nullptr);
        if (attachment->memory) vkFreeMemory(device_, attachment->memory, nullptr);
    }
}

void SceneTarget::createAttachment(VkPhysicalDevice physicalDevice, VkFormat format,
                                   VkImageUsageFlags usage, VkImageAspectFlags aspect,
                                   Attachment& target) {
    VkImageCreateInfo image{};
    image.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    image.imageType = VK_IMAGE_TYPE_2D;
    image.format = format;
    image.extent = {capacity_.width, capacity_.height, 1};
    image.mipLevels = 1;
    image.arrayLayers = 1;
    image.samples = VK_SAMPLE_COUNT_1_BIT;
    image.tiling = VK_IMAGE_TILING_OPTIMAL;
    image.usage = usage | VK_IMAGE_USAGE_SAMPLED_BIT;
    image.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    require(vkCreateImage(device_, &image, nullptr, &target.image), "vkCreateImage");

    VkMemoryRequirements requirements{};
    vkGetImageMemoryRequirements(device_, target.image, &requirements);
    VkMemoryAllocateInfo allocation{};
    allocation.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocation.allocationSize = requirements.size;
    allocation.memoryTypeIndex = findMemoryType(physicalDevice, requirements.memoryTypeBits,
                                                 VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    require(vkAllocateMemory(device_, &allocation, nullptr, &target.memory), "vkAllocateMemory");
    require(vkBindImageMemory(device_, target.image, target.memory, 0), "vkBindImageMemory");

    VkImageViewCreateInfo view{};
    view.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view.image = target.image;
    view.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view.format = format;
    view.subresourceRange = {aspect, 0, 1, 0, 1};
    require(vkCreateImageView(device_, &view, nullptr, &target.view), "vkCreateImageView");
}

void SceneTarget::initialize(const Context& context, bool captureDepth, VkFormat preferredColor) {
    const auto physicalDevice = context.physicalDevice();
    const auto depthFormat = chooseDepthFormat(physicalDevice);
    const auto colorFormat = chooseColorFormat(physicalDevice, preferredColor);
    createAttachment(physicalDevice, colorFormat, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                     (captureDepth ? VK_IMAGE_USAGE_TRANSFER_SRC_BIT : 0),
                     VK_IMAGE_ASPECT_COLOR_BIT, color_);
    createAttachment(physicalDevice, depthFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT |
                     (captureDepth ? VK_IMAGE_USAGE_TRANSFER_SRC_BIT : 0), VK_IMAGE_ASPECT_DEPTH_BIT, depth_);
    if (captureDepth)
        createAttachment(physicalDevice, colorFormat, VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                         VK_IMAGE_ASPECT_COLOR_BIT, coast_);
    if (captureDepth)
        createAttachment(physicalDevice, depthFormat, VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                         VK_IMAGE_ASPECT_DEPTH_BIT, snapshot_);

    std::array<VkAttachmentDescription, 2> attachments{};
    attachments[0].format = colorFormat;
    attachments[1].format = depthFormat;
    for (auto& attachment : attachments) {
        attachment.samples = VK_SAMPLE_COUNT_1_BIT;
        attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        attachment.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    }

    const VkAttachmentReference color{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    const VkAttachmentReference depth{1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &color;
    subpass.pDepthStencilAttachment = &depth;

    constexpr auto writeStages = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT
                               | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT
                               | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    constexpr auto writeAccess = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT
                               | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    const auto graphicsAndCopy = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT | writeStages;
    const auto attachmentRead = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
    const std::array<VkSubpassDependency, 2> dependencies{{
        {VK_SUBPASS_EXTERNAL, 0, graphicsAndCopy, writeStages | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
         VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT | writeAccess,
         attachmentRead | writeAccess | VK_ACCESS_SHADER_READ_BIT, 0},
        {0, VK_SUBPASS_EXTERNAL, writeStages, graphicsAndCopy,
         writeAccess, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_READ_BIT | attachmentRead | writeAccess, 0}
    }};

    VkRenderPassCreateInfo pass{};
    pass.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    pass.attachmentCount = static_cast<std::uint32_t>(attachments.size());
    pass.pAttachments = attachments.data();
    pass.subpassCount = 1;
    pass.pSubpasses = &subpass;
    pass.dependencyCount = static_cast<std::uint32_t>(dependencies.size());
    pass.pDependencies = dependencies.data();
    require(vkCreateRenderPass(device_, &pass, nullptr, &renderPass_), "vkCreateRenderPass");

    if (captureDepth) {
        for (auto& attachment : attachments) {
            attachment.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
            attachment.initialLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        }
        require(vkCreateRenderPass(device_, &pass, nullptr, &overlayPass_), "vkCreateRenderPass (overlay)");
    }

    const std::array views{color_.view, depth_.view};
    VkFramebufferCreateInfo frame{};
    frame.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    frame.renderPass = renderPass_;
    frame.attachmentCount = static_cast<std::uint32_t>(views.size());
    frame.pAttachments = views.data();
    frame.width = capacity_.width;
    frame.height = capacity_.height;
    frame.layers = 1;
    require(vkCreateFramebuffer(device_, &frame, nullptr, &framebuffer_), "vkCreateFramebuffer");
}

void SceneTarget::record(VkCommandBuffer commands, VkClearColorValue clear,
                         const std::function<void(VkCommandBuffer)>& draw) const {
    recordPass(commands, renderPass_, clear, draw);
}

void SceneTarget::setExtent(VkExtent2D extent) {
    if (!extent.width || !extent.height || extent.width > capacity_.width || extent.height > capacity_.height)
        throw std::invalid_argument("Scene viewport exceeds attachment bounds");
    extent_ = extent;
}

// Copy only the active scene rectangle. A resized render scale may use a
// smaller rectangle than the allocation containing it.
static void captureOpaque(VkCommandBuffer commands, VkImage source, VkImage target,
                          VkExtent2D extent, VkImageAspectFlagBits aspect) {
    constexpr VkImageLayout sampled = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    constexpr VkImageLayout transferSrc = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    constexpr VkImageLayout transferDst = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    std::array<VkImageMemoryBarrier, 2> barriers{};
    for (auto& barrier : barriers) {
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.subresourceRange = {aspect, 0, 1, 0, 1};
    }
    barriers[0].image = source;
    barriers[0].oldLayout = sampled;
    barriers[0].newLayout = transferSrc;
    const bool depth=aspect==VK_IMAGE_ASPECT_DEPTH_BIT;
    barriers[0].srcAccessMask = depth ? VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT : VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    barriers[0].dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    barriers[1].image = target;
    barriers[1].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    barriers[1].newLayout = transferDst;
    barriers[1].dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    const auto stages = depth ? VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT :
                                VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    vkCmdPipelineBarrier(commands, stages | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                         VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 2, barriers.data());

    VkImageCopy copy{};
    copy.srcSubresource = copy.dstSubresource = {aspect, 0, 0, 1};
    copy.extent = {extent.width, extent.height, 1};
    vkCmdCopyImage(commands, source, transferSrc, target, transferDst, 1, &copy);

    barriers[0].oldLayout = transferSrc;
    barriers[0].newLayout = sampled;
    barriers[0].srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    barriers[0].dstAccessMask = depth ?
        VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT :
        VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    barriers[1].oldLayout = transferDst;
    barriers[1].newLayout = sampled;
    barriers[1].srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barriers[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         stages | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                         0, 0, nullptr, 0, nullptr, 2, barriers.data());
}

void SceneTarget::captureCoast(VkCommandBuffer commands) const {
    captureOpaque(commands,color_.image,coast_.image,extent_,VK_IMAGE_ASPECT_COLOR_BIT);
}

void SceneTarget::recordOverlay(VkCommandBuffer commands,
                                const std::function<void(VkCommandBuffer)>& draw,
                                const std::function<void(VkCommandBuffer)>& prepare) const {
    captureOpaque(commands,depth_.image,snapshot_.image,extent_,VK_IMAGE_ASPECT_DEPTH_BIT);
    if (prepare) prepare(commands);
    recordPass(commands, overlayPass_, {}, draw);
}

void SceneTarget::recordPass(VkCommandBuffer commands, VkRenderPass renderPass, VkClearColorValue clear,
                             const std::function<void(VkCommandBuffer)>& draw) const {
    const std::array clears{VkClearValue{.color = clear}, VkClearValue{.depthStencil = {0.0f, 0}}};
    VkRenderPassBeginInfo pass{};
    pass.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    pass.renderPass = renderPass;
    pass.framebuffer = framebuffer_;
    pass.renderArea.extent = extent_;
    pass.clearValueCount = static_cast<std::uint32_t>(clears.size());
    pass.pClearValues = clears.data();
    vkCmdBeginRenderPass(commands, &pass, VK_SUBPASS_CONTENTS_INLINE);
    try {
        draw(commands);
    } catch (...) {
        vkCmdEndRenderPass(commands);
        throw;
    }
    vkCmdEndRenderPass(commands);
}

}
