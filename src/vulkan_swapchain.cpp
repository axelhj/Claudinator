#include "vulkan_swapchain.hpp"

#include "vulkan_context.hpp"
#include "vulkan_buffer.hpp"

#include <algorithm>
#include <array>
#include <exception>
#include <limits>
#include <stdexcept>

namespace vk {
namespace {

VkSurfaceFormatKHR chooseFormat(const Context& context) {
    std::uint32_t count = 0;
    require(vkGetPhysicalDeviceSurfaceFormatsKHR(context.physicalDevice(), context.surface(),
                                                &count, nullptr),
            "vkGetPhysicalDeviceSurfaceFormatsKHR");
    std::vector<VkSurfaceFormatKHR> formats(count);
    require(vkGetPhysicalDeviceSurfaceFormatsKHR(context.physicalDevice(), context.surface(),
                                                &count, formats.data()),
            "vkGetPhysicalDeviceSurfaceFormatsKHR");
    if (formats.empty()) throw std::runtime_error("Vulkan surface has no supported formats");

    for (const auto preferred : {VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM,
                                 VK_FORMAT_B8G8R8A8_SRGB, VK_FORMAT_R8G8B8A8_SRGB}) {
        for (const auto& format : formats) {
            if (format.format == preferred && format.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR)
                return format;
        }
    }
    throw std::runtime_error("Vulkan surface has no supported SDR color format");
}

VkCompositeAlphaFlagBitsKHR chooseAlpha(VkCompositeAlphaFlagsKHR supported) {
    constexpr std::array modes{VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,
                               VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
                               VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR,
                               VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR};
    for (const auto mode : modes) {
        if (supported & mode) return mode;
    }
    throw std::runtime_error("Vulkan surface has no supported compositing modes");
}

}

Swapchain::Swapchain(const Context& context) : context_(context) {}

std::unique_ptr<Swapchain> Swapchain::create(const Context& context, VkExtent2D pixelSize, bool uncapped) {
    std::unique_ptr<Swapchain> result(new Swapchain(context));
    result->initialize(pixelSize, uncapped);
    return result;
}

Swapchain::~Swapchain() {
    const auto device = context_.device();
    vkDeviceWaitIdle(device);
    if (completed_) vkDestroyFence(device, completed_, nullptr);
    if (acquired_) vkDestroySemaphore(device, acquired_, nullptr);
    if (commandPool_) vkDestroyCommandPool(device, commandPool_, nullptr);
    for (const Target& target : targets_) {
        if (target.ready) vkDestroySemaphore(device, target.ready, nullptr);
        if (target.framebuffer) vkDestroyFramebuffer(device, target.framebuffer, nullptr);
        if (target.view) vkDestroyImageView(device, target.view, nullptr);
        if (!swapchain_ && target.image) vkDestroyImage(device, target.image, nullptr);
        if (target.ownedMemory) vkFreeMemory(device, target.ownedMemory, nullptr);
    }
    if (renderPass_) vkDestroyRenderPass(device, renderPass_, nullptr);
    if (swapchain_) vkDestroySwapchainKHR(device, swapchain_, nullptr);
}

void Swapchain::createSurfaceImages(VkExtent2D pixelSize, bool uncapped) {
    const auto device = context_.device();
    VkSurfaceCapabilitiesKHR caps{};
    require(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(context_.physicalDevice(), context_.surface(), &caps),
            "vkGetPhysicalDeviceSurfaceCapabilitiesKHR");
    if (!(caps.supportedUsageFlags & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT))
        throw std::runtime_error("Vulkan swapchain does not support color attachments");

    extent_ = caps.currentExtent;
    if (extent_.width == std::numeric_limits<std::uint32_t>::max()) {
        extent_.width = std::clamp(pixelSize.width, caps.minImageExtent.width, caps.maxImageExtent.width);
        extent_.height = std::clamp(pixelSize.height, caps.minImageExtent.height, caps.maxImageExtent.height);
    }
    if (extent_.width == 0 || extent_.height == 0)
        throw std::runtime_error("Vulkan swapchain extent is empty");

    const auto format = chooseFormat(context_);
    format_ = format.format;
    std::uint32_t imageCount = caps.minImageCount + 1;
    if (caps.maxImageCount) imageCount = std::min(imageCount, caps.maxImageCount);

    VkSwapchainCreateInfoKHR swapchainInfo{};
    swapchainInfo.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    swapchainInfo.surface = context_.surface();
    swapchainInfo.minImageCount = imageCount;
    swapchainInfo.imageFormat = format.format;
    swapchainInfo.imageColorSpace = format.colorSpace;
    swapchainInfo.imageExtent = extent_;
    swapchainInfo.imageArrayLayers = 1;
    swapchainInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    canReadback_ = (caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) != 0;
    if (canReadback_) swapchainInfo.imageUsage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    swapchainInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    swapchainInfo.preTransform = caps.currentTransform;
    swapchainInfo.compositeAlpha = chooseAlpha(caps.supportedCompositeAlpha);
    swapchainInfo.presentMode = VK_PRESENT_MODE_FIFO_KHR;
    if (uncapped) {
        std::uint32_t count = 0;
        require(vkGetPhysicalDeviceSurfacePresentModesKHR(context_.physicalDevice(), context_.surface(), &count, nullptr),
                "vkGetPhysicalDeviceSurfacePresentModesKHR");
        std::vector<VkPresentModeKHR> modes(count);
        require(vkGetPhysicalDeviceSurfacePresentModesKHR(context_.physicalDevice(), context_.surface(), &count, modes.data()),
                "vkGetPhysicalDeviceSurfacePresentModesKHR");
        if (std::ranges::find(modes, VK_PRESENT_MODE_IMMEDIATE_KHR) != modes.end())
            swapchainInfo.presentMode = VK_PRESENT_MODE_IMMEDIATE_KHR;
        else if (std::ranges::find(modes, VK_PRESENT_MODE_MAILBOX_KHR) != modes.end())
            swapchainInfo.presentMode = VK_PRESENT_MODE_MAILBOX_KHR;
    }
    swapchainInfo.clipped = VK_TRUE;
    require(vkCreateSwapchainKHR(device, &swapchainInfo, nullptr, &swapchain_), "vkCreateSwapchainKHR");

    require(vkGetSwapchainImagesKHR(device, swapchain_, &imageCount, nullptr), "vkGetSwapchainImagesKHR");
    std::vector<VkImage> images(imageCount);
    require(vkGetSwapchainImagesKHR(device, swapchain_, &imageCount, images.data()), "vkGetSwapchainImagesKHR");
    targets_.resize(imageCount);
    for (std::size_t i = 0; i < targets_.size(); ++i) targets_[i].image = images[i];
}

void Swapchain::createOffscreenImages(VkExtent2D pixelSize) {
    extent_ = pixelSize;
    format_ = VK_FORMAT_R8G8B8A8_UNORM;
    canReadback_ = true;
    const auto device = context_.device();
    VkImageCreateInfo image{};
    image.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    image.imageType = VK_IMAGE_TYPE_2D;
    image.format = format_;
    image.extent = {extent_.width, extent_.height, 1};
    image.mipLevels = image.arrayLayers = 1;
    image.samples = VK_SAMPLE_COUNT_1_BIT;
    image.tiling = VK_IMAGE_TILING_OPTIMAL;
    image.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    image.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    targets_.resize(2);
    for (auto& target : targets_) {
        require(vkCreateImage(device, &image, nullptr, &target.image), "vkCreateImage");
        VkMemoryRequirements requirements{};
        vkGetImageMemoryRequirements(device, target.image, &requirements);
        VkMemoryAllocateInfo allocation{};
        allocation.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        allocation.allocationSize = requirements.size;
        allocation.memoryTypeIndex = findMemoryType(context_.physicalDevice(), requirements.memoryTypeBits,
                                                     VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        require(vkAllocateMemory(device, &allocation, nullptr, &target.ownedMemory), "vkAllocateMemory");
        require(vkBindImageMemory(device, target.image, target.ownedMemory, 0), "vkBindImageMemory");
    }
}

void Swapchain::initialize(VkExtent2D pixelSize, bool uncapped) {
    const auto device = context_.device();
    if (context_.surface()) createSurfaceImages(pixelSize, uncapped);
    else createOffscreenImages(pixelSize);

    VkAttachmentDescription color{};
    color.format = format_;
    color.samples = VK_SAMPLE_COUNT_1_BIT;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    color.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    color.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    color.finalLayout = swapchain_ ? VK_IMAGE_LAYOUT_PRESENT_SRC_KHR : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

    const VkAttachmentReference colorTarget{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &colorTarget;

    VkSubpassDependency dependency{};
    dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
    dependency.dstSubpass = 0;
    dependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependency.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

    VkRenderPassCreateInfo passInfo{};
    passInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    passInfo.attachmentCount = 1;
    passInfo.pAttachments = &color;
    passInfo.subpassCount = 1;
    passInfo.pSubpasses = &subpass;
    passInfo.dependencyCount = 1;
    passInfo.pDependencies = &dependency;
    require(vkCreateRenderPass(device, &passInfo, nullptr, &renderPass_), "vkCreateRenderPass");

    VkSemaphoreCreateInfo semaphoreInfo{};
    semaphoreInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    for (auto& target : targets_) {
        VkImageViewCreateInfo viewInfo{};
        viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        viewInfo.image = target.image;
        viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        viewInfo.format = format_;
        viewInfo.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        require(vkCreateImageView(device, &viewInfo, nullptr, &target.view), "vkCreateImageView");

        VkFramebufferCreateInfo frameInfo{};
        frameInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        frameInfo.renderPass = renderPass_;
        frameInfo.attachmentCount = 1;
        frameInfo.pAttachments = &target.view;
        frameInfo.width = extent_.width;
        frameInfo.height = extent_.height;
        frameInfo.layers = 1;
        require(vkCreateFramebuffer(device, &frameInfo, nullptr, &target.framebuffer), "vkCreateFramebuffer");
        if (swapchain_) require(vkCreateSemaphore(device, &semaphoreInfo, nullptr, &target.ready), "vkCreateSemaphore");
    }
    if (swapchain_) require(vkCreateSemaphore(device, &semaphoreInfo, nullptr, &acquired_), "vkCreateSemaphore");

    VkFenceCreateInfo fenceInfo{};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    require(vkCreateFence(device, &fenceInfo, nullptr, &completed_), "vkCreateFence");

    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.queueFamilyIndex = context_.queueFamily();
    require(vkCreateCommandPool(device, &poolInfo, nullptr, &commandPool_), "vkCreateCommandPool");

    VkCommandBufferAllocateInfo allocation{};
    allocation.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocation.commandPool = commandPool_;
    allocation.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocation.commandBufferCount = 1;
    require(vkAllocateCommandBuffers(device, &allocation, &commands_), "vkAllocateCommandBuffers");
}

void Swapchain::finishFrame() const {
    require(vkWaitForFences(context_.device(), 1, &completed_, VK_TRUE,
                            std::numeric_limits<std::uint64_t>::max()), "vkWaitForFences");
    require(vkResetCommandPool(context_.device(), commandPool_, 0), "vkResetCommandPool");
}

bool Swapchain::present(VkClearColorValue clear, const std::function<void(VkCommandBuffer)>& draw,
                        const std::function<void(VkCommandBuffer)>& beforePresent,
                        std::vector<unsigned char>* screenshot) {
    constexpr auto forever = std::numeric_limits<std::uint64_t>::max();
    const auto device = context_.device();
    require(vkWaitForFences(device, 1, &completed_, VK_TRUE, forever), "vkWaitForFences");

    if (screenshot) {
        screenshot->clear();
        if (!canReadback_) throw std::runtime_error("Vulkan surface does not support screenshots");
        if (!readback_) {
            const VkDeviceSize bytes = VkDeviceSize(extent_.width) * extent_.height * 4;
            readback_ = UploadBuffer::create(context_, bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT);
        }
    }

    std::uint32_t imageIndex = 0;
    const auto acquired = swapchain_ ? vkAcquireNextImageKHR(device, swapchain_, forever, acquired_, nullptr, &imageIndex)
                                     : VK_SUCCESS;
    if (!swapchain_) std::swap(targets_[0], targets_[1]);
    if (acquired == VK_ERROR_OUT_OF_DATE_KHR) return false;
    if (acquired != VK_SUBOPTIMAL_KHR) require(acquired, "vkAcquireNextImageKHR");
    const Target& target = targets_[imageIndex];

    require(vkResetCommandPool(device, commandPool_, 0), "vkResetCommandPool");
    VkCommandBufferBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    require(vkBeginCommandBuffer(commands_, &begin), "vkBeginCommandBuffer");

    const VkClearValue clearValue{.color = clear};
    VkRenderPassBeginInfo pass{};
    pass.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    pass.renderPass = renderPass_;
    pass.framebuffer = target.framebuffer;
    pass.renderArea.extent = extent_;
    pass.clearValueCount = 1;
    pass.pClearValues = &clearValue;
    std::exception_ptr failure;
    try {
        if (beforePresent) beforePresent(commands_);
        vkCmdBeginRenderPass(commands_, &pass, VK_SUBPASS_CONTENTS_INLINE);
        draw(commands_);
    } catch (...) {
        // Discard any partial render passes. A surface acquisition still needs
        // a submit and present to consume its semaphore and return the image.
        failure = std::current_exception();
        require(vkResetCommandPool(device, commandPool_, 0), "vkResetCommandPool");
        if (!swapchain_) throw;
        require(vkBeginCommandBuffer(commands_, &begin), "vkBeginCommandBuffer");
        vkCmdBeginRenderPass(commands_, &pass, VK_SUBPASS_CONTENTS_INLINE);
        screenshot = nullptr;
    }
    vkCmdEndRenderPass(commands_);
    if (screenshot) recordScreenshot(target.image);
    require(vkEndCommandBuffer(commands_), "vkEndCommandBuffer");

    constexpr VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.waitSemaphoreCount = swapchain_ ? 1u : 0u;
    submit.pWaitSemaphores = &acquired_;
    submit.pWaitDstStageMask = &waitStage;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &commands_;
    submit.signalSemaphoreCount = swapchain_ ? 1u : 0u;
    submit.pSignalSemaphores = &target.ready;
    require(vkResetFences(device, 1, &completed_), "vkResetFences");
    require(vkQueueSubmit(context_.queue(), 1, &submit, completed_), "vkQueueSubmit");

    VkPresentInfoKHR presentInfo{};
    presentInfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    presentInfo.waitSemaphoreCount = 1;
    presentInfo.pWaitSemaphores = &target.ready;
    presentInfo.swapchainCount = 1;
    presentInfo.pSwapchains = &swapchain_;
    presentInfo.pImageIndices = &imageIndex;
    const auto result = swapchain_ ? vkQueuePresentKHR(context_.queue(), &presentInfo) : VK_SUCCESS;
    if (screenshot) {
        require(vkWaitForFences(device, 1, &completed_, VK_TRUE, forever), "vkWaitForFences");
        readScreenshot(*screenshot);
    }
    if (failure) std::rethrow_exception(failure);
    if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR) return false;
    require(result, "vkQueuePresentKHR");
    return acquired != VK_SUBOPTIMAL_KHR;
}

void Swapchain::recordScreenshot(VkImage image) {
    VkImageMemoryBarrier transition{};
    transition.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    transition.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    transition.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    transition.oldLayout = swapchain_ ? VK_IMAGE_LAYOUT_PRESENT_SRC_KHR : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    transition.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    transition.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    transition.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    transition.image = image;
    transition.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdPipelineBarrier(commands_, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                         VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &transition);

    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {extent_.width, extent_.height, 1};
    vkCmdCopyImageToBuffer(commands_, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                           readback_->handle(), 1, &copy);

    VkBufferMemoryBarrier host{};
    host.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
    host.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    host.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    host.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    host.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    host.buffer = readback_->handle();
    host.size = VK_WHOLE_SIZE;
    transition.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    transition.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    transition.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    transition.dstAccessMask = 0;
    vkCmdPipelineBarrier(commands_, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT,
                         0, 0, nullptr, 1, &host, swapchain_ ? 1u : 0u, &transition);
}

void Swapchain::readScreenshot(std::vector<unsigned char>& rgb) const {
    const auto source = readback_->view();
    const auto pixels = source.size() / 4;
    rgb.resize(pixels * 3);
    const bool bgra = format_ == VK_FORMAT_B8G8R8A8_UNORM || format_ == VK_FORMAT_B8G8R8A8_SRGB;
    for (std::size_t i = 0; i < pixels; ++i) {
        rgb[3 * i] = std::to_integer<unsigned char>(source[4 * i + (bgra ? 2 : 0)]);
        rgb[3 * i + 1] = std::to_integer<unsigned char>(source[4 * i + 1]);
        rgb[3 * i + 2] = std::to_integer<unsigned char>(source[4 * i + (bgra ? 0 : 2)]);
    }
}

}
