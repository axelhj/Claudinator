#include "shader_src.hpp"
#include "vulkan_bake.hpp"
#include "vulkan_buffer.hpp"
#include "vulkan_context.hpp"
#include "vulkan_draw.hpp"
#include "vulkan_draw_bindings.hpp"
#include "vulkan_pipeline.hpp"
#include "vulkan_shader.hpp"

#include <glm/gtc/packing.hpp>

#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <stdexcept>

namespace {
constexpr VkExtent2D extent{2, 2};
constexpr int phases = 4;
using RGB = std::array<float, 3>;
struct Layer {
    RGB rgb;
    float opacity, depth;
    int identity, phase;
    int farLevel = -1;
};

struct Samplers {
    VkDevice device;
    VkSampler sampler = VK_NULL_HANDLE;
    VkDescriptorSetLayout layout = VK_NULL_HANDLE;
    VkDescriptorPool pool = VK_NULL_HANDLE;
    VkDescriptorSet set = VK_NULL_HANDLE;

    ~Samplers() {
        if (pool) vkDestroyDescriptorPool(device, pool, nullptr);
        if (layout) vkDestroyDescriptorSetLayout(device, layout, nullptr);
        if (sampler) vkDestroySampler(device, sampler, nullptr);
    }

    void initialize(std::initializer_list<std::pair<std::uint32_t, std::span<const VkImageView>>> textures) {
        VkSamplerCreateInfo samplerInfo{};
        samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        vk::require(vkCreateSampler(device, &samplerInfo, nullptr, &sampler), "transition sampler");

        std::vector<VkDescriptorSetLayoutBinding> slots;
        std::uint32_t count = 0;
        for (auto [binding, views] : textures) {
            const auto size = std::uint32_t(views.size());
            slots.push_back({binding, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, size,
                             VK_SHADER_STAGE_FRAGMENT_BIT, nullptr});
            count += size;
        }
        VkDescriptorSetLayoutCreateInfo layoutInfo{};
        layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        layoutInfo.bindingCount = std::uint32_t(slots.size());
        layoutInfo.pBindings = slots.data();
        vk::require(vkCreateDescriptorSetLayout(device, &layoutInfo, nullptr, &layout), "transition descriptor layout");

        const VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, count};
        VkDescriptorPoolCreateInfo poolInfo{};
        poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        poolInfo.maxSets = 1;
        poolInfo.poolSizeCount = 1;
        poolInfo.pPoolSizes = &size;
        vk::require(vkCreateDescriptorPool(device, &poolInfo, nullptr, &pool), "transition descriptor pool");
        VkDescriptorSetAllocateInfo alloc{};
        alloc.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        alloc.descriptorPool = pool;
        alloc.descriptorSetCount = 1;
        alloc.pSetLayouts = &layout;
        vk::require(vkAllocateDescriptorSets(device, &alloc, &set), "transition descriptor set");

        for (auto [binding, views] : textures) {
            std::vector<VkDescriptorImageInfo> images;
            for (auto view : views)
                images.push_back({sampler, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL});
            VkWriteDescriptorSet write{};
            write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            write.dstSet = set;
            write.dstBinding = binding;
            write.descriptorCount = std::uint32_t(images.size());
            write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            write.pImageInfo = images.data();
            vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
        }
    }

    void bind(VkCommandBuffer commands, VkPipelineLayout pipeline) const {
        vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline, 0, 1, &set, 0, nullptr);
    }
};

struct CompositeLayout {
    VkDevice device;
    VkPipelineLayout handle = VK_NULL_HANDLE;
    ~CompositeLayout() { if (handle) vkDestroyPipelineLayout(device, handle, nullptr); }
};

vk::ShaderProgram compile(const ShaderLoader& load, const char* vertex, const char* fragment) {
    std::string log;
    const auto vs = expandIncludes(vertex, load, log);
    if (!vs) throw std::runtime_error(log);
    const auto fs = expandIncludes(fragment, load, log);
    if (!fs) throw std::runtime_error(log);
    auto program = vk::compileProgram(*vs, *fs, log);
    if (!program) throw std::runtime_error(log);
    return program;
}

constexpr auto vertexSource = R"glsl(#version 460 core
#include "draw.glsl"
layout(location = 0) out vec3 vWorldPos;
layout(location = 8) flat out uint vTransitionId;
void main() {
    vec2 p = vec2((vertexIndex << 1) & 2, vertexIndex & 2) * 2.0 - 1.0;
    gl_Position = vec4(p, uMin.x, 1);
    vWorldPos = vec3(0);
    vTransitionId = uint(uMin.y);
}
)glsl";

constexpr auto surfaceSource = R"glsl(
#include "draw.glsl"
#include "foliage.glsl"
#include "lod_fade.glsl"
layout(location = 0) in vec3 vWorldPos;
layout(location = 0) out vec4 oColor;
#include "alpha.glsl"
#ifndef PBR_ALPHA_TARGET
layout(location = 1) out uint oIdentity;
#endif
void main() {
    oColor = vec4(uTint, 1);
    oIdentity = 0u;
    fragmentAlpha = uFade;
    fragmentPhase = int(uMin.z);
    if (uFarTileLevel >= 0) {
        fragmentAlpha = farTileOpacity(vec2(0), false);
        fragmentPhase = transitionPhase();
    }
    alphaOutput();
}
)glsl";

constexpr auto baseCopySource = R"glsl(#version 460 core
layout(binding = 12) uniform sampler2D uBase;
layout(location = 0) out vec4 oColor;
void main() { oColor = texelFetch(uBase, ivec2(gl_FragCoord.xy), 0); }
)glsl";


}

#include "vulkan_interiors.hpp"
#include "vulkan_weather.hpp"
#include "vulkan_contacts.hpp"
#include "vulkan_bends.hpp"
#include "vulkan_sea.hpp"
#include "vulkan_masonry.hpp"
#include "vulkan_clouds.hpp"

void checkVulkanTransitions(const vk::Context& context, const ShaderLoader& load) {
    const ShaderLoader shaders = [&](const std::string& name) -> std::optional<std::string> {
        if (name == "transition.vert") return vertexSource;
        if (name == "transition.frag") return std::string("#version 460 core\n#define PBR_ALPHA_TARGET\n") + surfaceSource;
        if (name == "transition_base.frag") return std::string("#version 460 core\n") + surfaceSource;
        if (name == "transition_copy.frag") return baseCopySource;
        return load(name);
    };
    constexpr std::array formats{VK_FORMAT_R16G16B16A16_SFLOAT, VK_FORMAT_R32_UINT};
    const auto makeSurface = [&] {
        return vk::BakeTarget::create(context, extent, 1, 1, formats, VK_IMAGE_VIEW_TYPE_2D,
                                      VK_FORMAT_D32_SFLOAT);
    };
    const auto base = makeSurface();
    std::array<std::unique_ptr<vk::BakeTarget>, phases> targets;
    std::array<VkImageView, phases> colors{}, ids{}, depths{};
    for (int i = 0; i < phases; ++i) {
        targets[i] = makeSurface();
        colors[i] = targets[i]->view(0);
        ids[i] = targets[i]->view(1);
        depths[i] = targets[i]->depth();
    }
    const auto final = vk::BakeTarget::create(context, extent, 1, 1, std::span(formats).first(1),
                                               VK_IMAGE_VIEW_TYPE_2D);
    constexpr std::array coverageFormat{VK_FORMAT_R8_UINT};
    const auto coverage = vk::BakeTarget::create(context, 1, 4, 1, coverageFormat, VK_IMAGE_VIEW_TYPE_2D_ARRAY);
    const auto upload = vk::UploadBuffer::create(context, 4, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    const auto readback = vk::UploadBuffer::create(context, 32, VK_BUFFER_USAGE_TRANSFER_DST_BIT);

    const auto device = context.device();
    const std::array baseColor{base->view()}, baseDepth{base->depth()}, farMask{coverage->view()};
    Samplers baseTextures{device}, alphaTextures{device}, compositeTextures{device};
    baseTextures.initialize({{14, farMask}});
    alphaTextures.initialize({{11, baseDepth}, {14, farMask}});
    compositeTextures.initialize({{0, colors}, {phases, ids}, {2 * phases, depths}, {3 * phases, baseColor}});
    const auto baseDraws = vk::DrawBindings::create(context, 16, baseTextures.layout);
    const auto alphaDraws = vk::DrawBindings::create(context, 16, alphaTextures.layout);
    CompositeLayout layout{device};
    VkPipelineLayoutCreateInfo pipelineInfo{};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pipelineInfo.setLayoutCount = 1;
    pipelineInfo.pSetLayouts = &compositeTextures.layout;
    vk::require(vkCreatePipelineLayout(device, &pipelineInfo, nullptr, &layout.handle), "transition pipeline layout");

    const auto opaqueShader = compile(shaders, "transition.vert", "transition_base.frag");
    const auto alphaShader = compile(shaders, "transition.vert", "transition.frag");
    const auto copyShader = compile(shaders, "fullscreen.vert", "transition_copy.frag");
    const auto compositeShader = compile(shaders, "fullscreen.vert", "alpha_composite.frag");
    const auto opaque = vk::GraphicsPipeline::create(device, {base->renderPass(), baseDraws->layout(),
        opaqueShader.vertex, opaqueShader.fragment, {}, {}, true, nullptr, vk::Blend::opaque, 2});
    const auto alpha = vk::GraphicsPipeline::create(device, {targets[0]->renderPass(), alphaDraws->layout(),
        alphaShader.vertex, alphaShader.fragment, {}, {}, true, nullptr, vk::Blend::opaque, 2});
    const auto copy = vk::GraphicsPipeline::create(device, {final->renderPass(), layout.handle,
        copyShader.vertex, copyShader.fragment, {}, {}});
    const auto composite = vk::GraphicsPipeline::create(device, {final->renderPass(), layout.handle,
        compositeShader.vertex, compositeShader.fragment, {}, {}, false, nullptr, vk::Blend::premultiplied});

    const auto draw = [](VkCommandBuffer commands, vk::DrawBindings& bindings, const Layer& layer, int phase) {
        vk::DrawUniforms uniforms{};
        uniforms.uMin = {layer.depth, float(layer.identity), float(layer.phase)};
        uniforms.uTint = {layer.rgb[0], layer.rgb[1], layer.rgb[2]};
        uniforms.uFade = layer.opacity;
        uniforms.uFarTileLevel = layer.farLevel;
        uniforms.uAlphaPass = phase >= 0;
        uniforms.uAlphaPhase = phase;
        bindings.bind(commands, uniforms);
        vkCmdDraw(commands, 3, 1, 0, 0);
    };

    bool passed = true;
    std::array<bool, phases> needsClear;
    needsClear.fill(true);
    const auto check = [&](const char* name, std::initializer_list<Layer> layers, RGB expected,
                           std::array<std::uint8_t, 4> coverageBytes = {}) {
        baseDraws->reset();
        alphaDraws->reset();
        upload->write(std::as_bytes(std::span(coverageBytes)));
        vk::submitImmediate(context, [&](VkCommandBuffer commands) {
            coverage->upload(commands, upload->handle());
            base->record(commands, [&](VkCommandBuffer cmd, std::uint32_t) {
                opaque->bind(cmd, extent);
                baseTextures.bind(cmd, baseDraws->layout());
                draw(cmd, *baseDraws, {{0, 1, 0}, 1, .1f, 0, 0}, -1);
                for (const auto& layer : layers) draw(cmd, *baseDraws, layer, -1);
            });
            for (int phase = 0; phase < phases; ++phase) {
                needsClear[phase] = targets[phase]->recordSparse(commands, needsClear[phase], [&](const auto& begin) {
                    alpha->bind(commands, extent);
                    alphaTextures.bind(commands, alphaDraws->layout());
                    for (const auto& layer : layers) {
                        if (layer.farLevel < 0 && (layer.phase != phase || layer.opacity <= .001f || layer.opacity >= .999f))
                            continue;
                        begin();
                        draw(commands, *alphaDraws, layer, phase);
                    }
                });
            }
            final->record(commands, [&](VkCommandBuffer cmd, std::uint32_t) {
                compositeTextures.bind(cmd, layout.handle);
                copy->bind(cmd, extent);
                vkCmdDraw(cmd, 3, 1, 0, 0);
                composite->bind(cmd, extent);
                vkCmdDraw(cmd, 3, 1, 0, 0);
            });
            final->read(commands, 0, readback->handle());
        });
        std::array<glm::uint64, extent.width * extent.height> pixels{};
        std::memcpy(pixels.data(), readback->view().data(), sizeof(pixels));
        for (const auto packed : pixels) {
            const auto actual = glm::unpackHalf4x16(packed);
            if (std::abs(actual.r - expected[0]) < .002f && std::abs(actual.g - expected[1]) < .002f
                && std::abs(actual.b - expected[2]) < .002f) continue;
            std::fprintf(stderr, "%s expected (%.3f, %.3f, %.3f), got (%.3f, %.3f, %.3f)\n",
                         name, expected[0], expected[1], expected[2], actual.r, actual.g, actual.b);
            passed = false;
            break;
        }
    };

    for (float t : {0.f, .25f, .5f, .75f, 1.f})
        check("complementary", {{{1, 0, 0}, t, .6f, 7, 0}, {{0, 0, 1}, 1 - t, .5f, 7, 1}}, {t, 0, 1 - t});
    check("self occlusion", {{{0, 1, 0}, .5f, .2f, 7, 0}, {{1, 0, 0}, .5f, .6f, 7, 0},
                             {{0, 0, 1}, .5f, .5f, 7, 1}}, {.5f, 0, .5f});
    check("unrelated objects", {{{1, 0, 0}, .5f, .6f, 7, 0}, {{0, 0, 1}, .5f, .5f, 9, 1}}, {.5f, .25f, .25f});
    check("unrelated object between two tree surfaces",
          {{{1, 0, 0}, .5f, .7f, 7, 0}, {{0, 1, 0}, .5f, .5f, 9, 2}, {{0, 0, 1}, .5f, .3f, 7, 1}},
          {.5f, .25f, .25f});
    check("three representations",
          {{{1, 0, 0}, .5f, .6f, 7, 0}, {{0, 0, 1}, .25f, .5f, 7, 1}, {{0, 1, 0}, .25f, .4f, 7, 2}},
          {.5f, .25f, .25f});
    check("cabin glass over three plant representations",
          {{{1, 0, 0}, .5f, .6f, 7, 0}, {{0, 0, 1}, .25f, .5f, 7, 1}, {{0, 1, 0}, .25f, .4f, 7, 2},
           {{0, 0, 1}, .5f, .8f, 13, 3}}, {.25f, .125f, .625f});
    check("leaf gap", {{{1, 0, 0}, .5f, .6f, 7, 0}, {{0, 0, 1}, 0, .5f, 7, 1}}, {.5f, .5f, 0});
    check("far tile pair", {{{1, 0, 0}, 0, .6f, 7, 0, 0}, {{0, 0, 1}, 0, .5f, 7, 0, 1}},
          {128.f / 255, 0, 127.f / 255}, {128, 255, 0, 0});
    check("far tile ancestors",
          {{{1, 0, 0}, 0, .6f, 7, 0, 0}, {{0, 0, 1}, 0, .5f, 7, 0, 1}, {{0, 0, 1}, 0, .4f, 7, 0, 2}},
          {128.f / 255, 0, 127.f / 255}, {128, 64, 255, 0});
    check("closest ready ancestor",
          {{{1, 0, 0}, 0, .6f, 7, 0, 0}, {{0, 0, 1}, 0, .5f, 7, 0, 1}, {{0, 1, 0}, 0, .4f, 7, 0, 2}},
          {128.f / 255, 0, 127.f / 255}, {128, 255, 255, 0});
    check("opaque occlusion", {{{0, 1, 0}, 1, .55f, 9, 0}, {{1, 0, 0}, .5f, .6f, 7, 0},
                               {{0, 0, 1}, .5f, .5f, 7, 1}}, {.5f, .5f, 0});
    if (!passed) throw std::runtime_error("Vulkan transition pixels differ from expected colors");
    checkWindowInteriors(context, load);
    checkWeatherSurfaces(context, load);
    checkContactShade(context, load);
    checkVehicleBends(context,load);
    checkSeaSurface(context, load);
    checkMasonryBake(context, load);
    checkCloudBake(context, load);
}
