#include "vulkan_pipeline.hpp"

#include "vulkan_context.hpp"
#include "startup_task.hpp"
#include "vulkan_startup.hpp"

#include <array>
#include <vector>

namespace vk {
namespace {

class ShaderModule {
public:
    ShaderModule(VkDevice device, std::span<const std::uint32_t> words) : device_(device) {
        VkShaderModuleCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        info.codeSize = words.size_bytes();
        info.pCode = words.data();
        require(vkCreateShaderModule(device_, &info, nullptr, &module_), "vkCreateShaderModule");
    }

    ~ShaderModule() { vkDestroyShaderModule(device_, module_, nullptr); }

    ShaderModule(const ShaderModule&) = delete;
    ShaderModule& operator=(const ShaderModule&) = delete;

    VkPipelineShaderStageCreateInfo stage(VkShaderStageFlagBits type) const {
        VkPipelineShaderStageCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        info.stage = type;
        info.module = module_;
        info.pName = "main";
        return info;
    }

private:
    VkDevice device_;
    VkShaderModule module_ = VK_NULL_HANDLE;
};

}

PipelineBatch::PipelineBatch() { active_=this; }
PipelineBatch::~PipelineBatch() { if (active_==this) active_=nullptr; }
void PipelineBatch::finish() {
    active_=nullptr;
    buildPipelines(unsigned(jobs_.size()),[this](unsigned i){ jobs_[i](); });
    jobs_.clear();
}

std::unique_ptr<GraphicsPipeline> GraphicsPipeline::create(VkDevice device, const PipelineInfo& info) {
    std::unique_ptr<GraphicsPipeline> pipeline(new GraphicsPipeline(device));
    const auto cache=StartupCache::pipelineCache();
    if (auto* batch=PipelineBatch::active_; batch && !info.fragmentConstants) {
        // The caller's spans often point to temporary SPIR-V or stack arrays.
        batch->jobs_.emplace_back([out=pipeline.get(),desc=info,cache,
                vertex=std::vector(info.vertex.begin(),info.vertex.end()),
                fragment=std::vector(info.fragment.begin(),info.fragment.end()),
                bindings=std::vector(info.bindings.begin(),info.bindings.end()),
                attributes=std::vector(info.attributes.begin(),info.attributes.end())]() mutable {
            desc.vertex=vertex;
            desc.fragment=fragment;
            desc.bindings=bindings;
            desc.attributes=attributes;
            out->initialize(desc,cache);
        });
    } else {
        ShaderProgress::startingPipeline();
        pipeline->initialize(info,cache);
        ShaderProgress::finishedPipeline();
    }
    return pipeline;
}

GraphicsPipeline::~GraphicsPipeline() {
    if (pipeline_) vkDestroyPipeline(device_, pipeline_, nullptr);
}

void GraphicsPipeline::initialize(const PipelineInfo& info,VkPipelineCache cache) {
    const ShaderModule vertex(device_, info.vertex);
    const ShaderModule fragment(device_, info.fragment);
    std::array stages{vertex.stage(VK_SHADER_STAGE_VERTEX_BIT),
                      fragment.stage(VK_SHADER_STAGE_FRAGMENT_BIT)};
    stages[1].pSpecializationInfo = info.fragmentConstants;

    VkPipelineVertexInputStateCreateInfo inputs{};
    inputs.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    inputs.vertexBindingDescriptionCount = static_cast<std::uint32_t>(info.bindings.size());
    inputs.pVertexBindingDescriptions = info.bindings.data();
    inputs.vertexAttributeDescriptionCount = static_cast<std::uint32_t>(info.attributes.size());
    inputs.pVertexAttributeDescriptions = info.attributes.data();

    VkPipelineInputAssemblyStateCreateInfo assembly{};
    assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkPipelineViewportStateCreateInfo viewport{};
    viewport.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewport.viewportCount = 1;
    viewport.scissorCount = 1;

    VkPipelineRasterizationStateCreateInfo rasterization{};
    rasterization.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rasterization.polygonMode = VK_POLYGON_MODE_FILL;
    rasterization.cullMode = info.cullMode;
    rasterization.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rasterization.depthBiasEnable = info.depthBias.constant != 0.0f || info.depthBias.slope != 0.0f;
    rasterization.depthBiasConstantFactor = info.depthBias.constant;
    rasterization.depthBiasSlopeFactor = info.depthBias.slope;
    rasterization.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo multisample{};
    multisample.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineDepthStencilStateCreateInfo depth{};
    depth.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depth.depthTestEnable = info.reversedDepth;
    depth.depthWriteEnable = info.reversedDepth && info.writeDepth && info.blend == Blend::opaque;
    depth.depthCompareOp = info.depthCompare;

    VkPipelineColorBlendAttachmentState color{};
    color.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT
                          | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    if (info.blend != Blend::opaque) {
        color.blendEnable = VK_TRUE;
        color.srcColorBlendFactor = info.blend == Blend::alpha ? VK_BLEND_FACTOR_SRC_ALPHA : VK_BLEND_FACTOR_ONE;
        color.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
        if (info.blend == Blend::alpha || info.blend == Blend::premultiplied)
            color.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        if (info.blend == Blend::transmittance) color.dstColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        if (info.blend == Blend::dualSource) color.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC1_COLOR;
        color.colorBlendOp = VK_BLEND_OP_ADD;
        color.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        color.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        color.alphaBlendOp = VK_BLEND_OP_ADD;
    }
    VkPipelineColorBlendStateCreateInfo blend{};
    blend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    const std::vector colors(info.colorAttachmentCount, color);
    blend.attachmentCount = info.colorAttachmentCount;
    blend.pAttachments = colors.data();

    constexpr std::array dynamicStates{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic{};
    dynamic.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamic.dynamicStateCount = static_cast<std::uint32_t>(dynamicStates.size());
    dynamic.pDynamicStates = dynamicStates.data();

    VkGraphicsPipelineCreateInfo pipeline{};
    pipeline.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipeline.stageCount = static_cast<std::uint32_t>(stages.size());
    pipeline.pStages = stages.data();
    pipeline.pVertexInputState = &inputs;
    pipeline.pInputAssemblyState = &assembly;
    pipeline.pViewportState = &viewport;
    pipeline.pRasterizationState = &rasterization;
    pipeline.pMultisampleState = &multisample;
    pipeline.pDepthStencilState = &depth;
    pipeline.pColorBlendState = &blend;
    pipeline.pDynamicState = &dynamic;
    pipeline.layout = info.layout;
    pipeline.renderPass = info.renderPass;
    require(vkCreateGraphicsPipelines(device_, cache, 1, &pipeline, nullptr, &pipeline_),
            "vkCreateGraphicsPipelines");
}

void GraphicsPipeline::bind(VkCommandBuffer commands, VkExtent2D extent) const {
    const VkViewport viewport{0.0f, 0.0f, static_cast<float>(extent.width),
                              static_cast<float>(extent.height), 0.0f, 1.0f};
    const VkRect2D scissor{{0, 0}, extent};
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);
    vkCmdSetViewport(commands, 0, 1, &viewport);
    vkCmdSetScissor(commands, 0, 1, &scissor);
}

}
