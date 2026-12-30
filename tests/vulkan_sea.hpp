#pragma once

namespace {
// Read the same patch after the streaming origin crosses a cell. In
// particular, negative coordinates must retain both gradients and values.
void checkSeaSurface(const vk::Context& context, const ShaderLoader& load) {
    constexpr VkExtent2D size{32, 4};
    constexpr std::array formats{VK_FORMAT_R16G16B16A16_SFLOAT};
    using Pixels = std::array<glm::uint64, size.width * size.height>;
    const auto target = vk::BakeTarget::create(context, size, 1, 1, formats, VK_IMAGE_VIEW_TYPE_2D);
    const auto readback = vk::UploadBuffer::create(context, sizeof(Pixels), VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    const auto bindings = vk::DrawBindings::create(context, 1);
    const ShaderLoader shaders = [&](const std::string& name) -> std::optional<std::string> {
        if (name != "sea_test.frag") return load(name);
        return R"glsl(#version 460 core
#include "draw.glsl"
#include "sea_noise.glsl"
layout(location = 0) out vec4 oColour;
void main() {
    int divisor = ivec4(93,39,18,7)[int(gl_FragCoord.y)];
    vec2 p = uMin.xy + gl_FragCoord.x * vec2(5.25, -2.125);
    vec3 surface = anchoredField(p, 2, divisor);
    const float h = 1. / 256.;
    vec2 dx = vec2(h * .5 * float(divisor), 0.);
    vec2 slope = vec2(anchoredNoise(p+dx,2,divisor)-anchoredNoise(p-dx,2,divisor),
                      anchoredNoise(p+dx.yx,2,divisor)-anchoredNoise(p-dx.yx,2,divisor)) / (2.*h);
    oColour = vec4(surface, length(slope - surface.yz));
}
)glsl";
    };
    const auto shader = compile(shaders, "fullscreen.vert", "sea_test.frag");
    const auto pipeline = vk::GraphicsPipeline::create(context.device(), {target->renderPass(), bindings->layout(),
        shader.vertex, shader.fragment, {}, {}});
    const auto sample = [&](glm::vec2 shift) {
        bindings->reset();
        vk::submitImmediate(context, [&](VkCommandBuffer commands) {
            target->record(commands, [&](VkCommandBuffer cmd, std::uint32_t) {
                pipeline->bind(cmd, size);
                vk::DrawUniforms u{};
                u.uRenderOrigin = glm::vec2(-4044800, 4139008) + shift;
                u.uMin = glm::vec3(-shift, 0.f);
                bindings->bind(cmd, u);
                vkCmdDraw(cmd, 3, 1, 0, 0);
            });
            target->read(commands, 0, readback->handle());
        });
        Pixels output;
        std::memcpy(output.data(), readback->view().data(), sizeof(output));
        return output;
    };
    const auto a = sample({0,0}), b = sample({256,-256});
    int slopes = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        const auto p = glm::unpackHalf4x16(a[i]), q = glm::unpackHalf4x16(b[i]);
        if (!(glm::length(glm::vec3(p - q)) < .002f && p.w < .012f && q.w < .012f))
            throw std::runtime_error("Ocean normal diverged from its surface or jumped at the origin change");
        if (glm::length(glm::vec2(p.y,p.z)) > .1f) ++slopes;
    }
    if (slopes < 64) throw std::runtime_error("Ocean slopes vanished");
}
}
