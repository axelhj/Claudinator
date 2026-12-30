#include "renderer_backend.hpp"

#include "app_window.hpp"
#include "rng.hpp"
#include "sea.hpp"
#include "vulkan_context.hpp"
#include "vulkan_draw.hpp"
#include "vulkan_scene_target.hpp"
#include "vulkan_shader.hpp"

#include <numbers>
#include <stdexcept>

namespace {

const std::array<glm::vec4, 20>& chopTerms() {
    static const std::array<glm::vec4, 20> terms = [] {
        std::array<glm::vec4, 20> out;
        float length = 34.0f;
        Rng r(0x5E4C);
        for (std::size_t i = 0; i < out.size(); ++i, length *= 0.82f) {
            const float k = 2.0f * std::numbers::pi_v<float> / length;
            const float angle = 0.6f + r.uniform(-1.4f, 1.4f);
            const float steep = glm::mix(0.05f, 0.14f, float(i) / float(out.size() - 1)) * r.uniform(0.6f, 1.0f);
            out[i] = {k * std::cos(angle), k * std::sin(angle), std::sqrt(9.81f * k), steep};
        }
        return out;
    }();
    return terms;
}

}

void Renderer::Backend::bindSceneSnapshots() {
    const auto& scene=appSceneTarget();
    if (const auto depth=scene.depthSnapshot(); depth!=lastSceneDepth) {
        writeTexture(5,shadowSampler,depth);
        writeTexture(11,shadowSampler,depth);
        writeTexture(5,shadowSampler,depth,compositeSet);
        lastSceneDepth=depth;
    }
    if (const auto color=scene.coastSnapshot();color!=lastCoast)
        writeTexture(18,linearSampler,color,compositeSet);
}

void Renderer::Backend::prepareCoast(VkCommandBuffer commands) {
    const auto& scene=appSceneTarget();
    // Initialize the sampled layout once on resize, then leave it alone
    // inland. The weight is also zero in the shader on those frames.
    if (scene.coastSnapshot()!=lastCoast || coastReflection>0.f) scene.captureCoast(commands);
    lastCoast=scene.coastSnapshot();
}

void Renderer::Backend::initOcean(const ShaderLoader& load) {
    const auto& context = appGraphicsContext();
    const ShaderLoader inputs = [&](const std::string& name) -> std::optional<std::string> {
        if (name == "ocean_coast.frag")
            return R"(#version 460 core
#define COAST_REFLECTIONS
#include "ocean.frag"
)";
        if (name == "ocean_single.frag")
            return R"(#version 460 core
#define OCEAN_SINGLE_OUTPUT
#define COAST_REFLECTIONS
#include "ocean.frag"
)";
        return load(name);
    };
    std::string log;
    const auto vertex = expandIncludes("ocean.vert", inputs, log);
    const auto fragment = expandIncludes(context.dualSourceBlend() ? "ocean_coast.frag" : "ocean_single.frag", inputs, log);
    if (!vertex || !fragment) throw std::runtime_error(log);
    const auto shaders = vk::compileProgram(*vertex, *fragment, log);
    if (!shaders) throw std::runtime_error(log);
    oceanPipeline = vk::GraphicsPipeline::create(context.device(), {appSceneTarget().renderPass(),
        bindings->layout(), shaders.vertex, shaders.fragment, {}, {}, true, nullptr,
        context.dualSourceBlend() ? vk::Blend::dualSource : vk::Blend::premultiplied
    });
}

void Renderer::Backend::drawOcean(VkCommandBuffer commands, const glm::mat4& viewProj, glm::vec3 eye,
                                  glm::dvec2 origin, double seconds) {
    vk::DrawUniforms uniforms{};
    uniforms.uSceneSize = size;
    uniforms.uCoastReflection = coastReflection;
    uniforms.uViewProj = viewProj;
    uniforms.uInvViewProj = glm::inverse(viewProj);
    uniforms.uCameraPos = eye;
    uniforms.uRenderOrigin = glm::vec2(origin);
    uniforms.uTime = float(seconds);
    uniforms.uCloudTime = float(seconds);
    const auto rings = sea::oceanGrid(origin, {eye.x,eye.z});
    for (std::size_t i=0; i<rings.size(); ++i) uniforms.uOceanRing[i].value = rings[i];
    const auto& swell = sea::swellTerms();
    for (std::size_t i = 0; i < swell.size(); ++i) {
        uniforms.uSwell[i].value = swell[i];
        uniforms.uSwellPhase[i].value = float(std::remainder(
            sea::wavePhase(swell[i], origin, seconds, int(i)), 2.0 * std::numbers::pi));
    }
    const auto& chop = chopTerms();
    for (std::size_t i = 0; i < chop.size(); ++i) {
        uniforms.uChop[i].value = chop[i];
        const double phase = glm::dot(glm::dvec2(chop[i]),origin) - double(chop[i].z)*seconds + 2.399963*i;
        uniforms.uChopPhase[i/4].value[int(i%4)] = float(std::remainder(phase, 2.*std::numbers::pi));
        uniforms.uChopTotal += chop[i].w;
    }
    glm::vec2 lo(1e9f), hi(-1e9f);
    for (const auto& w : wake) {
        const float age = float(seconds) - w.seconds;
        if (age >= 5.0f || uniforms.uWakeCount == int(kWakeSamples)) continue;
        const glm::vec2 point(w.position - origin);
        lo = glm::min(lo, point - 6.0f);
        hi = glm::max(hi, point + 6.0f);
        const auto i = uniforms.uWakeCount++;
        uniforms.uWake[i].value = {point, w.forward};
        uniforms.uWakeData[i].value = {age, w.strength};
    }
    uniforms.uWakeBounds = {lo.x, lo.y, hi.x, hi.y};
    oceanPipeline->bind(commands, appSceneTarget().extent());
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, bindings->layout(),
                            0, 1, &compositeSet, 0, nullptr);
    bindings->bind(commands, uniforms);
    vkCmdDraw(commands, sea::kOceanSide * sea::kOceanSide * 6, sea::kOceanLevels, 0, 0);
    vkCmdDraw(commands, 24, 1, 0, sea::kOceanLevels);
}
