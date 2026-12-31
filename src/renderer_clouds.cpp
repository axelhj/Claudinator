#include "renderer_backend.hpp"

#include "app_window.hpp"
#include "vulkan_context.hpp"
#include "vulkan_draw.hpp"
#include "vulkan_shader.hpp"

#include <stdexcept>

void Renderer::Backend::prepareCloudTargets() {
    const auto extent = appSceneTarget().capacity();
    const VkExtent2D half{(extent.width + 1) / 2, (extent.height + 1) / 2};
    if (cloudMarch && cloudMarch->extent().width == half.width && cloudMarch->extent().height == half.height)
        return;

    const auto& context = appGraphicsContext();
    constexpr std::array marchFormats{VK_FORMAT_R16G16B16A16_SFLOAT, VK_FORMAT_R32_SFLOAT};
    constexpr std::array colorFormat{VK_FORMAT_R16G16B16A16_SFLOAT};
    auto nextMarch = vk::BakeTarget::create(context, half, 1, 1, marchFormats, VK_IMAGE_VIEW_TYPE_2D);
    auto nextBlur = vk::BakeTarget::create(context, half, 1, 1, colorFormat, VK_IMAGE_VIEW_TYPE_2D);
    writeTexture(10, shadowSampler, nextMarch->view(0), blurSet);
    writeTexture(11, shadowSampler, nextMarch->view(1), blurSet);
    writeTexture(10, shadowSampler, nextBlur->view(), compositeSet);
    writeTexture(11, shadowSampler, nextMarch->view(1), compositeSet);
    cloudMarch = std::move(nextMarch);
    cloudBlur = std::move(nextBlur);
}

void Renderer::Backend::initClouds(const ShaderLoader& load) {
    // The target formats and subpasses are independent of drawable size.
    prepareCloudTargets();
    const auto& context = appGraphicsContext();
    std::string log;
    const auto vertex = expandIncludes("fullscreen.vert", load, log);
    if (!vertex) throw std::runtime_error(log);
    const auto make = [&](const char* name, VkRenderPass pass, std::uint32_t outputs, vk::Blend blend) {
        const auto fragment = expandIncludes(name, load, log);
        if (!fragment) throw std::runtime_error(log);
        const auto shaders = vk::compileProgram(*vertex, *fragment, log);
        if (!shaders) throw std::runtime_error(log);
        return vk::GraphicsPipeline::create(context.device(), {pass, bindings->layout(),
            shaders.vertex, shaders.fragment, {}, {}, false, nullptr, blend, outputs});
    };
    marchPipeline = make("clouds.frag", cloudMarch->renderPass(), 2, vk::Blend::opaque);
    blurPipeline = make("cloud_blur.frag", cloudBlur->renderPass(), 1, vk::Blend::opaque);
    upPipeline = make("cloud_up.frag", appSceneTarget().renderPass(), 1, vk::Blend::transmittance);
}

void Renderer::Backend::renderCloudTargets(VkCommandBuffer commands, const glm::mat4& invViewProj,
                                            glm::vec3 eye, glm::vec2 origin, float time) {
    timestamp(commands, Renderer::kGpuClouds, false);
    vk::DrawUniforms uniforms{};
    uniforms.uSceneSize = size;
    uniforms.uInvViewProj = invViewProj;
    uniforms.uCameraPos = eye;
    uniforms.uRenderOrigin = origin;
    uniforms.uCloudTime = time;
    const auto bake = [&](const vk::BakeTarget& target, const vk::GraphicsPipeline& pipeline, VkDescriptorSet set) {
        vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, bindings->layout(), 0, 1, &set, 0, nullptr);
        target.record(commands, [&](VkCommandBuffer cmd, std::uint32_t) {
            pipeline.bind(cmd, {unsigned(size.x + 1) / 2, unsigned(size.y + 1) / 2});
            bindings->bind(cmd, uniforms);
            vkCmdDraw(cmd, 3, 1, 0, 0);
        });
    };
    if (light.sunshine < 1.f) {
        bake(*cloudMarch, *marchPipeline, shadowSet);
        bake(*cloudBlur, *blurPipeline, blurSet);
    }
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, bindings->layout(), 0, 1, &shadowSet, 0, nullptr);
    timestamp(commands, Renderer::kGpuClouds, true);
}

void Renderer::Backend::drawClouds(VkCommandBuffer commands, const glm::mat4& invViewProj, glm::vec3 eye) {
    if (light.sunshine >= 1.f) return;
    vk::DrawUniforms uniforms{};
    uniforms.uSceneSize = size;
    uniforms.uInvViewProj = invViewProj;
    uniforms.uModel = glm::inverse(invViewProj);
    uniforms.uCameraPos = eye;
    upPipeline->bind(commands, appSceneTarget().extent());
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, bindings->layout(), 0, 1, &compositeSet, 0, nullptr);
    bindings->bind(commands, uniforms);
    vkCmdDraw(commands, 3, 1, 0, 0);
}
