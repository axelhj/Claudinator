#include "vulkan_tonemap.hpp"

#include "vulkan_context.hpp"
#include "vulkan_draw.hpp"
#include "vulkan_draw_bindings.hpp"
#include "vulkan_pipeline.hpp"
#include "vulkan_scene_target.hpp"
#include "vulkan_shader.hpp"
#include "vulkan_swapchain.hpp"

#include <stdexcept>

namespace vk {
TonemapPass::TonemapPass(VkDevice device) : device_(device) {}

std::unique_ptr<TonemapPass> TonemapPass::create(const Context& context, const SceneTarget& scene,
                                                const Swapchain& swapchain, const ShaderLoader& load) {
    std::unique_ptr<TonemapPass> pass(new TonemapPass(context.device()));
    pass->initialize(context, scene, swapchain, load);
    return pass;
}

TonemapPass::~TonemapPass() {
    pipeline_.reset();
    draws_.reset();
    if (pool_) vkDestroyDescriptorPool(device_, pool_, nullptr);
    if (sampler_) vkDestroySampler(device_, sampler_, nullptr);
    if (texturesLayout_) vkDestroyDescriptorSetLayout(device_, texturesLayout_, nullptr);
}

void TonemapPass::initialize(const Context& context, const SceneTarget& scene, const Swapchain& swapchain,
                             const ShaderLoader& load) {
    constexpr VkDescriptorSetLayoutBinding binding{
        0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr
    };
    VkDescriptorSetLayoutCreateInfo layout{};
    layout.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layout.bindingCount = 1;
    layout.pBindings = &binding;
    require(vkCreateDescriptorSetLayout(device_, &layout, nullptr, &texturesLayout_),
            "vkCreateDescriptorSetLayout");

    constexpr VkDescriptorPoolSize poolSize{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1};
    VkDescriptorPoolCreateInfo pool{};
    pool.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pool.maxSets = 1;
    pool.poolSizeCount = 1;
    pool.pPoolSizes = &poolSize;
    require(vkCreateDescriptorPool(device_, &pool, nullptr, &pool_), "vkCreateDescriptorPool");

    VkDescriptorSetAllocateInfo allocation{};
    allocation.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocation.descriptorPool = pool_;
    allocation.descriptorSetCount = 1;
    allocation.pSetLayouts = &texturesLayout_;
    require(vkAllocateDescriptorSets(device_, &allocation, &textures_), "vkAllocateDescriptorSets");

    VkSamplerCreateInfo sampler{};
    sampler.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sampler.magFilter = sampler.minFilter = VK_FILTER_NEAREST;
    sampler.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    sampler.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampler.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    require(vkCreateSampler(device_, &sampler, nullptr, &sampler_), "vkCreateSampler");

    const VkDescriptorImageInfo image{sampler_, scene.color(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet write{};
    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet = textures_;
    write.dstBinding = binding.binding;
    write.descriptorCount = 1;
    write.descriptorType = binding.descriptorType;
    write.pImageInfo = &image;
    vkUpdateDescriptorSets(device_, 1, &write, 0, nullptr);

    draws_ = DrawBindings::create(context, 1, texturesLayout_);
    std::string log;
    const auto vertex = expandIncludes("fullscreen.vert", load, log);
    if (!vertex) throw std::runtime_error(log);
    const auto fragment = expandIncludes("tonemap.frag", load, log);
    if (!fragment) throw std::runtime_error(log);
    const auto shaders = compileProgram(*vertex, *fragment, log);
    if (!shaders) throw std::runtime_error(log);
    const VkBool32 scaled = scene.extent().width != swapchain.extent().width
                         || scene.extent().height != swapchain.extent().height;
    const VkBool32 srgb = swapchain.format() == VK_FORMAT_B8G8R8A8_SRGB
                        || swapchain.format() == VK_FORMAT_R8G8B8A8_SRGB;
    constexpr std::array<VkSpecializationMapEntry, 2> entries{{
        {0, 0, sizeof(VkBool32)}, {1, sizeof(VkBool32), sizeof(VkBool32)}
    }};
    const std::array flags{srgb, scaled};
    const VkSpecializationInfo specialization{std::uint32_t(entries.size()), entries.data(), sizeof(flags), flags.data()};
    pipeline_ = GraphicsPipeline::create(device_, {
        swapchain.renderPass(), draws_->layout(), shaders.vertex, shaders.fragment, {}, {}, false, &specialization
    });
}

void TonemapPass::record(VkCommandBuffer commands, VkExtent2D extent, float health, float fade) {
    pipeline_->bind(commands, extent);
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, draws_->layout(),
                            0, 1, &textures_, 0, nullptr);
    DrawUniforms uniforms{};
    uniforms.uHealth = {health, fade};
    draws_->reset();
    draws_->bind(commands, uniforms);
    vkCmdDraw(commands, 3, 1, 0, 0);
}

} // namespace vk
