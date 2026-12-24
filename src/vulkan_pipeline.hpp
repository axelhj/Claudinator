#pragma once

#include <vulkan/vulkan.h>

#include <cstdint>
#include <memory>
#include <span>

namespace vk {

enum class Blend { opaque, alpha, additive, premultiplied, dualSource, transmittance };

struct PipelineInfo {
    VkRenderPass renderPass = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    std::span<const std::uint32_t> vertex;
    std::span<const std::uint32_t> fragment;
    std::span<const VkVertexInputBindingDescription> bindings;
    std::span<const VkVertexInputAttributeDescription> attributes;
    bool reversedDepth = false;
    const VkSpecializationInfo* fragmentConstants = nullptr;
    Blend blend = Blend::opaque;
    std::uint32_t colorAttachmentCount = 1;
    struct { float constant = 0.0f, slope = 0.0f; } depthBias{};
    VkCompareOp depthCompare = VK_COMPARE_OP_GREATER;
    bool writeDepth = true;
    VkCullModeFlags cullMode = VK_CULL_MODE_NONE;
};

class GraphicsPipeline {
public:
    static std::unique_ptr<GraphicsPipeline> create(VkDevice device, const PipelineInfo& info);
    ~GraphicsPipeline();

    GraphicsPipeline(const GraphicsPipeline&) = delete;
    GraphicsPipeline& operator=(const GraphicsPipeline&) = delete;

    void bind(VkCommandBuffer commands, VkExtent2D extent) const;

private:
    explicit GraphicsPipeline(VkDevice device) : device_(device) {}
    void initialize(const PipelineInfo& info);

    VkDevice device_;
    VkPipeline pipeline_ = VK_NULL_HANDLE;
};

} // namespace vk
