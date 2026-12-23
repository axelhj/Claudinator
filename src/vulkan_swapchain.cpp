#include "vulkan_swapchain.hpp"

#include "vulkan_context.hpp"

#include <algorithm>
#include <array>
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

    for (const auto& format : formats)
        if (format.format == VK_FORMAT_B8G8R8A8_SRGB
            && format.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) return format;
    return formats.front();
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

} // namespace

std::unique_ptr<Swapchain> Swapchain::create(const Context& context, VkExtent2D pixelSize) {
    std::unique_ptr<Swapchain> result(new Swapchain(context));
    result->initialize(pixelSize);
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
    }
    if (renderPass_) vkDestroyRenderPass(device, renderPass_, nullptr);
    if (swapchain_) vkDestroySwapchainKHR(device, swapchain_, nullptr);
}

void Swapchain::initialize(VkExtent2D pixelSize) {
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
    swapchainInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    swapchainInfo.preTransform = caps.currentTransform;
    swapchainInfo.compositeAlpha = chooseAlpha(caps.supportedCompositeAlpha);
    swapchainInfo.presentMode = VK_PRESENT_MODE_FIFO_KHR;
    swapchainInfo.clipped = VK_TRUE;
    require(vkCreateSwapchainKHR(device, &swapchainInfo, nullptr, &swapchain_), "vkCreateSwapchainKHR");

    VkAttachmentDescription color{};
    color.format = format.format;
    color.samples = VK_SAMPLE_COUNT_1_BIT;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    color.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    color.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    color.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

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

    require(vkGetSwapchainImagesKHR(device, swapchain_, &imageCount, nullptr), "vkGetSwapchainImagesKHR");
    std::vector<VkImage> images(imageCount);
    require(vkGetSwapchainImagesKHR(device, swapchain_, &imageCount, images.data()), "vkGetSwapchainImagesKHR");
    targets_.resize(imageCount);

    VkSemaphoreCreateInfo semaphoreInfo{};
    semaphoreInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    for (std::size_t i = 0; i < targets_.size(); ++i) {
        auto& target = targets_[i];
        VkImageViewCreateInfo viewInfo{};
        viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        viewInfo.image = images[i];
        viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        viewInfo.format = format.format;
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
        require(vkCreateSemaphore(device, &semaphoreInfo, nullptr, &target.ready), "vkCreateSemaphore");
    }
    require(vkCreateSemaphore(device, &semaphoreInfo, nullptr, &acquired_), "vkCreateSemaphore");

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

bool Swapchain::present(VkClearColorValue clear, const std::function<void(VkCommandBuffer)>& draw) {
    constexpr auto forever = std::numeric_limits<std::uint64_t>::max();
    const auto device = context_.device();
    require(vkWaitForFences(device, 1, &completed_, VK_TRUE, forever), "vkWaitForFences");

    std::uint32_t imageIndex = 0;
    const auto acquired = vkAcquireNextImageKHR(device, swapchain_, forever, acquired_, nullptr, &imageIndex);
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
    vkCmdBeginRenderPass(commands_, &pass, VK_SUBPASS_CONTENTS_INLINE);
    draw(commands_);
    vkCmdEndRenderPass(commands_);
    require(vkEndCommandBuffer(commands_), "vkEndCommandBuffer");

    constexpr VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.waitSemaphoreCount = 1;
    submit.pWaitSemaphores = &acquired_;
    submit.pWaitDstStageMask = &waitStage;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &commands_;
    submit.signalSemaphoreCount = 1;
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
    const auto result = vkQueuePresentKHR(context_.queue(), &presentInfo);
    if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR) return false;
    require(result, "vkQueuePresentKHR");
    return acquired != VK_SUBOPTIMAL_KHR;
}

} // namespace vk
