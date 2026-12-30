#pragma once

#include "material_id.hpp"
#include "daylight.hpp"

namespace {

// Use the production material functions and uniform layout with a small
// constant patch. Read the surface before lighting or tone mapping.
void checkWeatherSurfaces(const vk::Context& context, const ShaderLoader& load) {
    constexpr VkExtent2D size{2, 2};
    constexpr std::array formats{VK_FORMAT_R16G16B16A16_SFLOAT};
    const auto target = vk::BakeTarget::create(context, size, 1, 1, formats, VK_IMAGE_VIEW_TYPE_2D);
    const auto readback = vk::UploadBuffer::create(context, 4 * sizeof(glm::uint64), VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    const auto bindings = vk::DrawBindings::create(context, 1);
    const ShaderLoader shaders = [&](const std::string& name) -> std::optional<std::string> {
        if (name == "weather_test.vert") return R"glsl(#version 460 core
#define main sceneVertex
#include "pbr.vert"
#undef main
void main() {
    vec2 p = vec2((vertexIndex << 1) & 2, vertexIndex & 2) * 2.0 - 1.0;
    gl_Position = vec4(p, 0, 1);
    vMaterial = uDebugOff;
    vWindowId = uint(uMin.x);
    vUv = vec2(uFade, 4.);
    vNormal = uTint;
    vWorldPos = vec3(p.x, 0., p.y) * .01;
    vColor = vec3(.14);
    vPineCover = 0.;
    vTransitionId = 0u;
    vMiddlePhase = 0;
    vFade = 1.;
}
)glsl";
        if (name == "weather_test.frag") return R"glsl(#version 460 core
#define main sceneFragment
#include "pbr.glsl"
#undef main
void main() {
    vec3 n = vNormal, base = vColor;
    float roughness = .7, metal = 0.;
    surfaceWeather(vNormal, base, roughness, metal, n);
    oColor = vec4(base, roughness);
}
)glsl";
        return load(name);
    };
    const auto shader = compile(shaders, "weather_test.vert", "weather_test.frag");
    const auto pipeline = vk::GraphicsPipeline::create(context.device(), {target->renderPass(), bindings->layout(),
        shader.vertex, shader.fragment, {}, {}});
    auto patch = [&](Material material, float snow, float rain, float lateral = 0.f,
                     bool vertical = false, bool moving = false) {
        bindings->reset();
        dayclock::Light light;
        light.weather = {snow, rain, .8f, 0};
        bindings->setDaylight(light.uniforms());
        vk::submitImmediate(context, [&](VkCommandBuffer commands) {
            target->record(commands, [&](VkCommandBuffer cmd, std::uint32_t) {
                pipeline->bind(cmd, size);
                vk::DrawUniforms u{};
                u.uDebugOff = static_cast<unsigned>(material);
                u.uTint = vertical ? glm::vec3(0,0,1) : glm::vec3(0,1,0);
                u.uMoving = moving;
                u.uFade = lateral;
                bindings->bind(cmd, u);
                vkCmdDraw(cmd, 3, 1, 0, 0);
            });
            target->read(commands, 0, readback->handle());
        });
        glm::uint64 pixel;
        std::memcpy(&pixel, readback->view().data(), sizeof(pixel));
        return glm::unpackHalf4x16(pixel);
    };
    auto dry = patch(Material::Asphalt, 0, 0);
    auto wet = patch(Material::Asphalt, 0, 1);
    auto centre = patch(Material::Asphalt, 1, 0, 1.75f);
    auto wheel = patch(Material::Asphalt, 1, 0, .94f);
    if (!(dry.r > .13f && dry.r < .15f && wet.r < dry.r && wet.a < dry.a && centre.r > wheel.r && wheel.r > dry.r))
        throw std::runtime_error("Rain sheen or snow compaction missing on asphalt");
    if (!(patch(Material::Shingles, 1, 0).r > .5f && patch(Material::Shingles, 1, 0, 0, true) == dry &&
          patch(Material::TrimPaint, 1, 0, 0, false, true) == dry && patch(Material::FloorBoards, 1, 1) == dry))
        throw std::runtime_error("Snow should settle on roofs and spare walls, vehicle trim and floors");
}
}
