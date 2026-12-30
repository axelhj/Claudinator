#include "renderer_backend.hpp"

#include "app_window.hpp"
#include "vulkan_context.hpp"
#include "vulkan_draw.hpp"
#include "vulkan_scene_target.hpp"
#include "vulkan_shader.hpp"

#include <glm/gtc/constants.hpp>
#include <stdexcept>

void Renderer::Backend::initEffects(const ShaderLoader& load) {
    std::string log;
    const ShaderLoader vertexInput = [&](const std::string& name) -> std::optional<std::string> {
        if (name == "marker_input.vert")
            return "#version 460 core\n#define MARKER_VERTEX_INPUT\n#include \"marker.vert\"\n";
        return load(name);
    };
    const auto vertex = expandIncludes("marker_input.vert", vertexInput, log);
    const auto fragment = expandIncludes("marker.frag", load, log);
    if (!vertex || !fragment) throw std::runtime_error(log);
    const auto shaders = vk::compileProgram(*vertex, *fragment, log);
    if (!shaders) throw std::runtime_error(log);
    constexpr VkVertexInputBindingDescription binding{0, sizeof(EffectVertex), VK_VERTEX_INPUT_RATE_VERTEX};
    constexpr std::array<VkVertexInputAttributeDescription, 2> attributes{{
        {0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(EffectVertex, position)},
        {1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(EffectVertex, color)},
    }};
    const auto device = appGraphicsContext().device();
    const auto renderPass = appSceneTarget().renderPass();
    additiveEffects = vk::GraphicsPipeline::create(device, {
        renderPass, bindings->layout(), shaders.vertex, shaders.fragment, std::span(&binding, 1),
        attributes, true, nullptr, vk::Blend::additive
    });
    const auto wetVertex = expandIncludes("precipitation.vert", load, log);
    const auto wetFragment = expandIncludes("precipitation.frag", load, log);
    if (!wetVertex || !wetFragment) throw std::runtime_error(log);
    const auto wetShaders = vk::compileProgram(*wetVertex, *wetFragment, log);
    if (!wetShaders) throw std::runtime_error(log);
    precipitationPipeline = vk::GraphicsPipeline::create(device, {
        renderPass, bindings->layout(), wetShaders.vertex, wetShaders.fragment, {}, {}, true, nullptr,
        vk::Blend::premultiplied
    });
    const auto particleVertex = expandIncludes("particle.vert", load, log);
    const auto particleFragment = expandIncludes("particle.frag", load, log);
    if (!particleVertex || !particleFragment) throw std::runtime_error(log);
    const auto particleShaders = vk::compileProgram(*particleVertex, *particleFragment, log);
    if (!particleShaders) throw std::runtime_error(log);
    constexpr VkVertexInputBindingDescription particleBinding{0, sizeof(EffectVertex), VK_VERTEX_INPUT_RATE_INSTANCE};
    particlePipeline = vk::GraphicsPipeline::create(device, {
        renderPass, bindings->layout(), particleShaders.vertex, particleShaders.fragment,
        std::span(&particleBinding, 1), attributes, true, nullptr, vk::Blend::premultiplied
    });
}

void Renderer::Backend::updateEffects(const Camera& camera, double seconds) {
    std::vector<EffectVertex> vertices;
    const auto eye = camera.precisePosition();
    for (const auto& marker : markers) {
        constexpr int sides = 24;
        const auto center = glm::vec3(marker.pos - eye);
        const float pulse = 0.85f + 0.15f * float(std::sin(seconds * 3.0));
        const auto addStrip = [&](float bottomRadius, float topRadius, float bottomY, float topY,
                                  float bottomAlpha, float topAlpha) {
            const auto point = [&](float angle, float radius, float height, float alpha) {
                return EffectVertex{glm::vec4(center + glm::vec3(radius * std::cos(angle), height,
                                                                radius * std::sin(angle)), 1.0f),
                                    glm::vec4(marker.colour * (alpha * 4.0f), alpha)};
            };
            for (int i = 0; i < sides; ++i) {
                const float a = glm::two_pi<float>() * float(i) / float(sides);
                const float b = glm::two_pi<float>() * float(i + 1) / float(sides);
                const auto p0 = point(a, bottomRadius, bottomY, bottomAlpha);
                const auto p1 = point(b, bottomRadius, bottomY, bottomAlpha);
                const auto p2 = point(b, topRadius, topY, topAlpha);
                const auto p3 = point(a, topRadius, topY, topAlpha);
                vertices.insert(vertices.end(), {p0, p1, p2, p0, p2, p3});
            }
        };
        if (marker.ring) {
            const float radius = missions::kReach;
            addStrip(radius, radius, 0.0f, 2.5f, 0.55f * pulse, 0.0f);
            addStrip(radius - 0.35f, radius, 0.08f, 0.08f, 0.8f, 0.8f);
            addStrip(0.5f, 0.5f, 0.0f, 120.0f, 0.5f, 0.0f);
        } else {
            // The bright core starts 1.7 m lower, with a skirt down to
            // the pavement. Leave the speaker's face visible at close range.
            addStrip(0.55f, 0.35f, 0.0f, 0.6f, 0.48f * pulse, 0.7f * pulse);
            addStrip(0.35f, 0.35f, 0.6f, 4.3f, 0.7f * pulse, 0.0f);
            addStrip(0.9f, 1.3f, 0.04f, 0.04f, 0.6f, 0.6f);
        }
    }
    markerVertices = static_cast<std::uint32_t>(vertices.size());

    std::vector<std::pair<double, std::size_t>> sorted;
    sorted.reserve(particles.size());
    for (std::size_t i = 0; i < particles.size(); ++i)
        sorted.emplace_back(-glm::length(particles[i].pos - eye), i);
    std::sort(sorted.begin(), sorted.end());
    for (const auto& entry : sorted) {
        const auto i = entry.second;
        const auto& particle = particles[i];
        vertices.push_back({{glm::vec3(particle.pos - eye), particle.size},
                            {float(particle.kind), particle.fade(), particle.shade,
                             particle.phase}});
    }
    particleCount = static_cast<std::uint32_t>(sorted.size());
    if (vertices.empty()) return;
    const auto bytes = std::as_bytes(std::span(vertices));
    if (!effects || effects->view().size() < bytes.size())
        effects = vk::UploadBuffer::create(appGraphicsContext(), bytes.size() * 2, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    effects->write(bytes);
}

void Renderer::Backend::drawEffects(VkCommandBuffer commands, const glm::mat4& viewProj,
                                    glm::vec3 right, glm::vec3 up, glm::vec3 eye, float far, bool drawParticles) {
    if (drawParticles ? !particleCount : !markerVertices) return;
    vk::DrawUniforms uniforms{};
    uniforms.uViewProj = viewProj;
    uniforms.uCameraPos = eye;
    uniforms.uRight = right;
    uniforms.uUp = up;
    uniforms.uNearFar = {Camera::kNear, far};
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, bindings->layout(),
                            0, 1, &shadowSet, 0, nullptr);
    bindings->bind(commands, uniforms);
    const VkBuffer buffer = effects->handle();
    if (!drawParticles) {
        constexpr VkDeviceSize offset = 0;
        vkCmdBindVertexBuffers(commands, 0, 1, &buffer, &offset);
        additiveEffects->bind(commands, appSceneTarget().extent());
        vkCmdDraw(commands, markerVertices, 1, 0, 0);
    } else {
        const VkDeviceSize offset = VkDeviceSize(markerVertices) * sizeof(EffectVertex);
        vkCmdBindVertexBuffers(commands, 0, 1, &buffer, &offset);
        particlePipeline->bind(commands, appSceneTarget().extent());
        vkCmdDraw(commands, 6, particleCount, 0, 0);
    }
}

void Renderer::Backend::drawPrecipitation(VkCommandBuffer commands, const glm::mat4& viewProj, glm::vec3 right,
                                           glm::vec3 up, glm::dvec3 eye, double seconds) {
    const float intensity = (light.weather.y + light.weather.w) * light.precipitationDensity;
    if (intensity < .002f) return;
    vk::DrawUniforms u{};
    u.uViewProj = viewProj;
    u.uRight = right;
    u.uUp = up;
    u.uSceneSize = size;
    // Keep the particle lattice anchored in world coordinates even kilometres
    // from the origin. Wrap the camera in double precision before upload.
    u.uCameraPos = glm::vec3(glm::mod(eye, 36.0));
    u.uTime = float(std::fmod(seconds, 256.));
    u.uNearFar = {light.precipitationNear, intensity};
    precipitationPipeline->bind(commands, appSceneTarget().extent());
    bindings->bindScene(commands, u);
    vkCmdDraw(commands, 6, std::uint32_t(std::ceil(18000.f * intensity)), 0, 0);
}
