#pragma once

#include <vulkan/vulkan.h>

#include <cstdint>
#include <memory>
#include <span>

namespace vk {

struct PipelineInfo {
    VkRenderPass renderPass = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    std::span<const std::uint32_t> vertex;
    std::span<const std::uint32_t> fragment;
    std::span<const VkVertexInputBindingDescription> bindings;
    std::span<const VkVertexInputAttributeDescription> attributes;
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
