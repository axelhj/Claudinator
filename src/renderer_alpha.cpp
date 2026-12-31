#include "renderer_backend.hpp"
#include "plant_shader.hpp"

#include "app_window.hpp"
#include "vulkan_context.hpp"
#include "vulkan_draw.hpp"
#include "vulkan_shader.hpp"

#include <stdexcept>

void Renderer::Backend::prepareAlphaTargets() {
    const auto extent = appSceneTarget().capacity();
    if (alphaTargets[0] && alphaTargets[0]->extent().width == extent.width &&
        alphaTargets[0]->extent().height == extent.height) return;

    alphaNeedsClear.fill(true);
    constexpr std::array formats{VK_FORMAT_R16G16B16A16_SFLOAT, VK_FORMAT_R32_UINT};
    for (auto& target : alphaTargets)
        target = vk::BakeTarget::create(appGraphicsContext(), extent, 1, 1, formats, VK_IMAGE_VIEW_TYPE_2D,
                                       VK_FORMAT_D32_SFLOAT);

    constexpr std::array colourSlots{1u, 3u, 4u, 15u}, identitySlots{6u, 7u, 9u, 16u}, depthSlots{12u, 13u, 14u, 17u};
    for (std::size_t i = 0; i < alphaTargets.size(); ++i) {
        writeTexture(colourSlots[i], shadowSampler, alphaTargets[i]->view(0), compositeSet);
        writeTexture(identitySlots[i], shadowSampler, alphaTargets[i]->view(1), compositeSet);
        writeTexture(depthSlots[i], shadowSampler, alphaTargets[i]->depth(), compositeSet);
    }

    constexpr std::uint32_t phases = kCabinGlassPhase + 1;
    std::array<VkDescriptorSetLayoutBinding, 3> slots{};
    for (std::uint32_t i = 0; i < slots.size(); ++i)
        slots[i] = {i * phases, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, phases,
                    VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};

    if (!alphaLayout) {
        VkDescriptorSetLayoutCreateInfo layout{};
        layout.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        layout.bindingCount = std::uint32_t(slots.size());
        layout.pBindings = slots.data();
        vk::require(vkCreateDescriptorSetLayout(shadowDevice, &layout, nullptr, &alphaLayout),
                    "vkCreateDescriptorSetLayout (alpha)");

        const VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, phases * std::uint32_t(slots.size())};
        VkDescriptorPoolCreateInfo pool{};
        pool.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        pool.maxSets = 1;
        pool.poolSizeCount = 1;
        pool.pPoolSizes = &size;
        vk::require(vkCreateDescriptorPool(shadowDevice, &pool, nullptr, &alphaPool), "vkCreateDescriptorPool (alpha)");

        VkDescriptorSetAllocateInfo alloc{};
        alloc.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        alloc.descriptorPool = alphaPool;
        alloc.descriptorSetCount = 1;
        alloc.pSetLayouts = &alphaLayout;
        vk::require(vkAllocateDescriptorSets(shadowDevice, &alloc, &alphaSet), "vkAllocateDescriptorSets (alpha)");

        VkPipelineLayoutCreateInfo pipeline{};
        pipeline.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        pipeline.setLayoutCount = 1;
        pipeline.pSetLayouts = &alphaLayout;
        vk::require(vkCreatePipelineLayout(shadowDevice, &pipeline, nullptr, &alphaPipelineLayout),
                    "vkCreatePipelineLayout (alpha)");
    }

    std::array<std::array<VkDescriptorImageInfo, phases>, 3> images{};
    for (std::uint32_t i = 0; i < phases; ++i) {
        constexpr auto sampled = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        images[0][i] = {shadowSampler, alphaTargets[i]->view(0), sampled};
        images[1][i] = {shadowSampler, alphaTargets[i]->view(1), sampled};
        images[2][i] = {shadowSampler, alphaTargets[i]->depth(), sampled};
    }
    std::array<VkWriteDescriptorSet, 3> writes{};
    for (std::size_t i = 0; i < writes.size(); ++i) {
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = alphaSet;
        writes[i].dstBinding = slots[i].binding;
        writes[i].descriptorCount = phases;
        writes[i].descriptorType = slots[i].descriptorType;
        writes[i].pImageInfo = images[i].data();
    }
    vkUpdateDescriptorSets(shadowDevice, std::uint32_t(writes.size()), writes.data(), 0, nullptr);
}

void Renderer::Backend::initAlpha(const ShaderLoader& load, const ShaderSource& vertex, const ShaderSource& instanced,
                               std::span<const VkVertexInputBindingDescription> plantBindings,
                               std::span<const VkVertexInputAttributeDescription> attributes,
                               std::span<const VkVertexInputAttributeDescription> plantAttributes) {
    const ShaderLoader alphaLoad = [&](const std::string& name) -> std::optional<std::string> {
        if (auto source=plantShader(name)) return source;
        if (name == "pbr_alpha.frag") {
            std::string source = "#version 460 core\n#define PBR_ALPHA_TARGET\n#define PBR_VULKAN_CASCADES\n";
            return source + "#include \"pbr.frag\"\n";
        }
        return load(name);
    };
    std::string log;
    const auto fragment = expandIncludes("pbr_alpha.frag", alphaLoad, log);
    if (!fragment) throw std::runtime_error(log);
    const auto mesh = vk::compileProgram(vertex, *fragment, log);
    if (!mesh) throw std::runtime_error(log);
    const auto plant = vk::compileProgram(instanced, *fragment, log);
    if (!plant) throw std::runtime_error(log);
    const auto scene = appSceneTarget().renderPass();
    prepareAlphaTargets();
    const auto pass = alphaTargets[0]->renderPass();
    alphaMesh = vk::GraphicsPipeline::create(shadowDevice, {pass, bindings->layout(),
        mesh.vertex, mesh.fragment, std::span(&vk::kPackedBinding, 1), attributes, true, nullptr, vk::Blend::opaque, 2});
    alphaPlant = vk::GraphicsPipeline::create(shadowDevice, {pass, bindings->layout(),
        plant.vertex, plant.fragment, plantBindings, plantAttributes, true, nullptr, vk::Blend::opaque, 2});
    const auto leaves=expandIncludes("leaf.vert",alphaLoad,log);
    if (!leaves) throw std::runtime_error(log);
    const auto vegetation=[&](const ShaderSource& v,const char* name,bool alpha) {
        const auto src=expandIncludes(name,alphaLoad,log);
        if(!src) throw std::runtime_error(log);
        const auto pair=vk::compileProgram(v,*src,log);
        if(!pair) throw std::runtime_error(log);
        return vk::GraphicsPipeline::create(shadowDevice,{
            alpha ? pass : scene,bindings->layout(),pair.vertex,pair.fragment,
            plantBindings,plantAttributes,true,nullptr,vk::Blend::opaque,alpha ? 2u : 1u});
    };
    const auto atlas=expandIncludes("atlas.vert",alphaLoad,log);
    if (!atlas) throw std::runtime_error(log);
    atlasOpaque=vegetation(*atlas,"atlas.frag",false);
    atlasAlpha=vegetation(*atlas,"atlas_alpha.frag",true);
    leafOpaque=vegetation(*leaves,"leaf.frag",false);
    leafAlpha=vegetation(*leaves,"leaf_alpha.frag",true);
    const auto bark=expandIncludes("bark.vert",alphaLoad,log);
    if (!bark) throw std::runtime_error(log);
    barkOpaque=vegetation(*bark,"bark.frag",false);
    barkAlpha=vegetation(*bark,"bark_alpha.frag",true);
    const auto roots = expandIncludes("tree_footprint.frag", load, log);
    if (!roots) throw std::runtime_error(log);
    const auto footprint = vk::compileProgram(instanced, *roots, log);
    if (!footprint) throw std::runtime_error(log);
    alphaRoots = vk::GraphicsPipeline::create(shadowDevice, {pass, bindings->layout(),
        footprint.vertex, footprint.fragment, plantBindings, plantAttributes, true, nullptr, vk::Blend::opaque, 2});
    const auto compositeVertex = expandIncludes("fullscreen.vert", load, log);
    if (!compositeVertex) throw std::runtime_error(log);
    const auto overlay = [&](const char* name, VkPipelineLayout layout) {
        const auto src = expandIncludes(name, load, log);
        if (!src) throw std::runtime_error(log);
        const auto shaders = vk::compileProgram(*compositeVertex, *src, log);
        if (!shaders) throw std::runtime_error(log);
        return vk::GraphicsPipeline::create(shadowDevice, {scene, layout,
            shaders.vertex, shaders.fragment, {}, {}, false, nullptr, vk::Blend::premultiplied});
    };
    contacts = overlay("contact_shade.frag", bindings->layout());
    alphaComposite = overlay("alpha_composite.frag", alphaPipelineLayout);
}

void Renderer::Backend::drawAlphaComposite(VkCommandBuffer commands, const glm::mat4& projection) {
    if (!(debugOff & Renderer::kNoShadows)) {
        vk::DrawUniforms u{};
        u.uViewProj = projection;
        u.uSceneSize = size;
        contacts->bind(commands, appSceneTarget().extent());
        vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, bindings->layout(), 0, 1,
                                &shadowSet, 0, nullptr);
        bindings->bindScene(commands, u);
        vkCmdDraw(commands, 3, 1, 0, 0);
    }
    alphaComposite->bind(commands, appSceneTarget().extent());
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, alphaPipelineLayout, 0, 1,
                            &alphaSet, 0, nullptr);
    vkCmdDraw(commands, 3, 1, 0, 0);
}
