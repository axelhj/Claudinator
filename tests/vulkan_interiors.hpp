#pragma once
#include "daylight.hpp"

namespace {
void checkWindowInteriors(const vk::Context& context, const ShaderLoader& load) {
    constexpr VkExtent2D size{32, 32};
    constexpr std::array formats{VK_FORMAT_R16G16B16A16_SFLOAT};
    constexpr VkDeviceSize bytes = size.width * size.height * sizeof(glm::uint64);
    const auto target = vk::BakeTarget::create(context, size, 1, 1, formats, VK_IMAGE_VIEW_TYPE_2D);
    const auto readback = vk::UploadBuffer::create(context, bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    const auto bindings = vk::DrawBindings::create(context, 1);
    const ShaderLoader shaders = [&](const std::string& name) -> std::optional<std::string> {
        if (name != "window_interior_test.frag") return load(name);
        return R"glsl(#version 460 core
#include "draw.glsl"
#include "common.glsl"
#include "window.glsl"
#include "lighting.glsl"
layout(location = 0) in vec2 vNdc;
layout(location = 0) out vec4 oColor;
#include "sign.glsl"
const uint kFenceMaterial = 13u, kCarGlassMaterial = 29u;
uint vMaterial = kGlassMaterial, vWindowId = (kGlassShop << 28) | 1u;
vec3 vColor = vec3(1);
float vPineCover = 0.;
vec2 vUv;
vec3 vWorldPos;
vec3 metroCover(vec2 p, vec2 dx, vec2 dy) { return vec3(0); }
void uvTangents(vec3 p, vec2 uv, out vec3 dpdu, out vec3 dpdv) {
    dpdu = vec3(4, 0, 0);
    dpdv = vec3(0, 3, 0);
}

void stripMullions(uint id, vec2 uv, vec2 size, vec3 t, vec3 b, vec3 normal, vec3 tint,
                   inout vec3 base, inout float roughness, inout float metallic, inout vec3 f0,
                   inout float occlusion, inout vec3 n, inout vec3 emissive) {}
#include "window_shading.glsl"
#include "room_light.glsl"
void main() {
    vUv = (vNdc * .5 + .5) * uFade;
    vWorldPos = vec3(vUv * vec2(4, 3), 0);
    vec3 n = vec3(0, 0, 1), base = vec3(0), f0 = vec3(.04), emissive = vec3(0);
    if (uLayer == -3) {
        vec3 facade = facadeBounce(uDebugOff,vec3(.2),uTint,1.,vec3(uFade,0,0));
        oColor = vec4(facade,1.);
        return;
    }
    if (uLayer == -2) {
        vec3 p = uOffset+uTint;
        oColor = vec4(roomLight(vec3(.4),vec3(0,1,0),p,uFade),
                      occupantLight(p,vec3(.4),vec3(0,1,0),1.).r);
        return;
    }
    if (uLayer < 0) {
        vColor = vec3(0., 6., 0.);
        vPineCover = -3.8;
        oColor = vec4(laneReflection(vec3(1), normalize(uTint), n, vec3(1)), 1.);
        return;
    }
    if (uLayer > 35) {
        vMaterial = 2u;
        vWindowId = uint(uLayer);
        base = vec3(1);
    } else if (uLayer > 0) {
        vMaterial = kSignMaterial;
        vWindowId = kShopSign;
        base = vec3(shopLetter(uint(uLayer), vNdc * 8. + vec2(4., 6.), .3));
    }
    float roughness = .09, metallic = 0, occlusion = 1;
    shadeWindows(normalize(uTint), vec3(0, 0, 1), false, base, roughness, f0,
                 metallic, occlusion, n, emissive);
    oColor = vec4(emissive, uLayer > 0 ? base.r : officeVisibility(vec3(0, 0, 1)));
}
)glsl";
    };
    const auto shader = compile(shaders, "fullscreen.vert", "window_interior_test.frag");
    const auto pipeline = vk::GraphicsPipeline::create(context.device(), {target->renderPass(), bindings->layout(),
        shader.vertex, shader.fragment, {}, {}});
    const auto render = [&](glm::vec3 view, unsigned flags, float uvScale = 1.0f, float glow = 0.0f,
                            VkExtent2D viewport = {}, int layer = 0) {
        bindings->reset();
        dayclock::Light light;
        light.night = light.glow = glow;
        bindings->setDaylight(light.uniforms());
        vk::submitImmediate(context, [&](VkCommandBuffer commands) {
            target->record(commands, [&](VkCommandBuffer cmd, std::uint32_t) {
                pipeline->bind(cmd, viewport.width ? viewport : size);
                vk::DrawUniforms uniforms{};
                uniforms.uTint = view;
                uniforms.uDebugOff = flags;
                uniforms.uFade = uvScale;
                uniforms.uLayer = layer;
                if (layer==-2) {
                    // A room with two panels at x = +/-3 m.
                    uniforms.uOffset={0,10,0};
                    uniforms.uCameraPos={3,11.8f,0};
                    uniforms.uLobbyWindow={0,1,0,1};
                    uniforms.uLobbyBounds={0,0,6.05f,3.05f};
                    uniforms.uLobbyCeiling={0,0,0,3};
                }
                bindings->bind(cmd, uniforms);
                vkCmdDraw(cmd, 3, 1, 0, 0);
            });
            target->read(commands, 0, readback->handle());
        });
        std::array<glm::uint64, size.width * size.height> pixels{};
        std::memcpy(pixels.data(), readback->view().data(), sizeof(pixels));
        return pixels;
    };
    const auto floorLight = [&](float x,float gloss=0.f,float night=0.f) {
        auto image=render({x,0,0},0,gloss,night,{},-2);
        return glm::unpackHalf4x16(image.front());
    };
    const auto panel=floorLight(3), gap=floorLight(0);
    if (!(panel.r>gap.r+.10f && panel.r>panel.b && floorLight(3,.2f).r>panel.r+.09f &&
          glm::distance(floorLight(-.01f),floorLight(.01f))<.001f &&
          floorLight(5).b>floorLight(5,0,1).b+.04f))
        throw std::runtime_error("Ceiling panel spacing, floor reflection or exterior fill incorrect");
    if (!(panel.a>gap.a+.10f && floorLight(6).a<.01f && floorLight(7).a==0.f &&
          floorLight(3,0,1).a>panel.a+.05f))
        throw std::runtime_error("Indoor light missing from people or spilling onto the street");
    const auto bounce = [&](unsigned material, float y, float metres=12, float night=1) {
        auto image=render({0,y,1-std::abs(y)},material,metres,night,{},-3);
        return glm::vec3(glm::unpackHalf4x16(image.front()));
    };
    const auto wall=bounce(3,0), ground=bounce(25,1);
    if (!(wall.r>.012f && wall.r>wall.b && ground.b>ground.r &&
          bounce(3,0,12,0)==glm::vec3(0) && bounce(3,0,330)==glm::vec3(0) &&
          bounce(10,0)==glm::vec3(0) && bounce(0,1)==glm::vec3(0)))
        throw std::runtime_error("Nighttime facade fill leaked to windows, landscape, distance or daytime");
    const auto reflect = [&](glm::vec3 ray) {
        auto pane = render(ray, 0, 1, 0, {}, -1);
        return glm::unpackHalf4x16(pane[pane.size()/2]).r;
    };
    if (!(reflect({0,0,1}) < .32f && reflect({2,0,1}) == 1.f && reflect({-2,0,1}) == 1.f &&
          reflect({0,6,1}) == 1.f && reflect({0,0,-1}) == 1.f))
        throw std::runtime_error("Lane reflection failed to clear the opposite wall");
    constexpr int lantern = 0x5D000000 | (288 << 14) | (160 << 5) | 3;
    const auto porch = render({0, 0, 1}, 0, 4, 1, {}, lantern);
    const auto sunlit = render({0, 0, 1}, 0, 4, 0, {}, lantern);
    const auto centre = 16 * size.width + 16;
    const auto warm = glm::unpackHalf4x16(porch[centre]);
    const auto side = glm::unpackHalf4x16(porch[centre + 5]);
    if (!(warm.r > .25f && warm.b < warm.r && side.r > .01f && side.r < warm.r &&
          glm::unpackHalf4x16(porch.front()).r == 0 && glm::unpackHalf4x16(sunlit[centre]).r == 0))
        throw std::runtime_error("Porch lamp projection, falloff or night response is incorrect");
    for (int glyph = 10; glyph < 36; ++glyph) {
        const auto letters = render({0, 0, 1}, 0, 1, 1, {}, glyph);
        int solid = 0, edge = 0;
        for (auto pixel : letters) {
            const auto ink = glm::unpackHalf4x16(pixel);
            if (!(ink.a >= 0.f && ink.a <= 1.f && std::abs(ink.r - ink.a * .44f) < .001f))
                throw std::runtime_error("Invalid shop lettering coverage or lighting");
            solid += ink.a > .95f;
            edge += ink.a > .05f && ink.a < .95f;
        }
        if (solid < 40 || solid > 240 || edge < 12)
            throw std::runtime_error("Missing or aliased shop letter");
    }
    // Looking straight through a pane must hit the room behind it. Exact
    // zeros in a lateral direction used to cause a division by zero.
    const auto direct = render({0, 0, 1}, 0);
    const auto almost = render({-.00001f, -.00001f, 1}, 0);
    for (std::size_t i = 0; i < direct.size(); ++i) {
        const auto a = glm::unpackHalf4x16(direct[i]), b = glm::unpackHalf4x16(almost[i]);
        if (!(glm::length(a - b) < .001f && a.r > .001f))
            throw std::runtime_error("Head-on shop view lost the back wall or produced a non-finite colour");
    }
    const auto first = render({.25f, .15f, 1}, 0);
    const auto second = render({-.35f, .15f, 1}, 0);
    const auto disabled = render({.25f, .15f, 1}, 4);
    const auto distantDay = render({.25f, .15f, 1}, 0, 32);
    const auto distantNight = render({.25f, .15f, 1}, 0, 32, 1);
    if (std::abs(glm::unpackHalf4x16(distantDay.front()).a - .50f) > .001f ||
        std::abs(glm::unpackHalf4x16(distantNight.front()).a - .94f) > .001f)
        throw std::runtime_error("Office visibility did not follow daylight");
    constexpr VkExtent2D reduced{23, 23};
    const auto smaller = render({.25f, .15f, 1}, 0, 32, 1, reduced);
    float brightest = 0, parallax = 0, disabledLight = 0;
    for (std::size_t i = 0; i < first.size(); ++i) {
        const auto a = glm::vec3(glm::unpackHalf4x16(first[i]));
        const auto b = glm::vec3(glm::unpackHalf4x16(second[i]));
        brightest = std::max(brightest, glm::length(a));
        parallax = std::max(parallax, glm::length(a - b));
        disabledLight = std::max(disabledLight, glm::length(glm::vec3(glm::unpackHalf4x16(disabled[i]))));
        const auto day = glm::vec3(glm::unpackHalf4x16(distantDay[i]));
        const auto night = glm::vec3(glm::unpackHalf4x16(distantNight[i]));
        if (glm::length(night) < .05f || glm::length(day - night - glm::vec3(.023f)) > .001f)
            throw std::runtime_error("Distant shop lost its lamps or ambient lighting");
        if (i % size.width < reduced.width && i / size.width < reduced.height && smaller[i] != distantNight[i])
            throw std::runtime_error("Reduced viewport changed distant shop lighting");
    }
    if (brightest < .05f || parallax < .03f || disabledLight > .001f)
        throw std::runtime_error("Window interior radiance or view-dependent parallax is missing");
}
}
