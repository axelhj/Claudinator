#pragma once

#include "material_id.hpp"
#include "gen/quarry_works.hpp"
#include "daylight.hpp"

namespace {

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
    vUv = quarryFlow(vec2(uFade,4.),vMaterial,uint(uLayer),uCloudTime);
    vNormal = uTint;
    vWorldPos = vec3(p.x, 0., p.y) * .01;
    if (uRenderOrigin.x!=0.) {
        vWorldPos.xz += vec2(uFade,8.75);
        vUv.x = .94;
    }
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
    if (vMaterial==kSandLayer || vMaterial==kRockLayer) {
        oColor=vec4(vUv,quarryMasks(uWeather.xy,0.,1.-vNormal.y));
        return;
    }
    if (uRenderOrigin.x!=0. && vMaterial==kGroundMaterial) {
        vec2 p=vec2(uFade,8.75);
        vec3 rock=vec3(p.x,419.5,p.y);
        const mat3 turn=mat3(.8,-.6,0., .48,.64,-.6, .36,.48,.8);
        oColor=vec4(groundNoise(p,ivec2(8,6),13,vec2(9.),.01),
                    groundNoise(p,ivec2(7,24),20,vec2(31.),.01),
                    stoneNoise(rock,turn,3.7,false).w,
                    stoneNoise(rock,turn,.068,true).w);
        return;
    }
    if (vMaterial==kGroundMaterial) {
        float y=1.-uFade;
        vec3 n=vec3(sqrt(1.-y*y),y,0.);
        TerrainSurface surface=TerrainSurface(vec3(.05,.10,.03),.7,1.,n);
        mountainSurface(surface,vec2(0.),690.,n,uMoving ? .012 : 3.,.70,.72,0.,0.,
                        uMoving ? 10. : 5400.,uWeather.y,.62+.8*uWeather.x);
        oColor=vec4(surface.albedo,surface.occlusion);
        return;
    }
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
                     bool vertical = false, bool moving = false, glm::vec2 origin = {}) {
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
                u.uCloudTime = lateral;
                if (moving) u.uLayer=int(vertical ? gen::quarry::kDrop : gen::quarry::kFeed);
                u.uRenderOrigin = origin;
                bindings->bind(cmd, u);
                vkCmdDraw(cmd, 3, 1, 0, 0);
            });
            target->read(commands, 0, readback->handle());
        });
        glm::uint64 pixel;
        std::memcpy(&pixel, readback->view().data(), sizeof(pixel));
        return glm::unpackHalf4x16(pixel);
    };
    for (glm::vec2 origin : {glm::vec2(4006400,32512),glm::vec2(-10240000,9499904)}) {
        auto sample = [&](float offset, float shift) {
            return patch(Material::Ground,0,0,offset-shift,false,false,origin+glm::vec2(shift,0));
        };
        const auto a=sample(255.9375f,0), b=sample(255.9375f,256.f), c=sample(256.f,256.f);
        if (!(glm::length(a-b)<.003f && glm::length(b-c)>.01f))
            throw std::runtime_error("Terrain detail moved at a cell edge or lost its centimetre-scale variation");
        for (auto snow : {0.f,1.f}) {
            float variation=0.f;
            const auto road = [&](float offset,float shift) {
                return patch(Material::Asphalt,snow,1.f-snow,offset-shift,false,false,origin+glm::vec2(shift,0));
            };
            const auto centre=road(256.f,0);
            for (float dx : {-.1875f,-.0625f,.0625f,.1875f}) {
                auto p=road(256.f+dx,0), q=road(256.f+dx,256.f);
                if (glm::length(p-q)>.003f) throw std::runtime_error("Road weather shifts when the camera rebases");
                variation=std::max(variation,glm::length(p-centre));
            }
            if (variation<.001f) throw std::runtime_error("Rain or slush snapped to a coarse world-coordinate grid");
        }
    }
    for (bool close : {false,true}) {
        const auto turf=[&](float slope,float grain=.475f,float paved=0.f) {
            return patch(Material::Ground,grain,paved,slope,false,close);
        };
        auto flat=turf(0), seam=turf(.02f), hill=turf(.039f);
        if (!(flat.r+.045f<seam.r && seam.r+.045f<hill.r && hill.g>.24f &&
              glm::length(turf(.0199f)-turf(.0201f))<.005f))
            throw std::runtime_error("Mountain turf has a sharp slope boundary or lost the broad hillside pattern");
        if (!(glm::length(flat-turf(.039f,.475f,.32f))<.001f &&
              std::abs(turf(.039f,.475f,.16f).r-.5f*(flat.r+hill.r))<.002f))
            throw std::runtime_error("Mountain turf should gradually blend into paving");
        auto detail=turf(.039f,1.f).r-turf(.039f,0.f).r;
        if (!(close ? detail>.05f : detail<.001f))
            throw std::runtime_error("Mountain turf should retain grass grain only when resolved");
    }
    for (auto material:{Material::Sand,Material::Rock}) {
        const auto pile=patch(material,.5f,.5f,.5f);
        const auto belt=patch(material,1.f,1.f,.5f,false,true);
        const auto drop=patch(material,1.f,1.f,.5f,true,true);
        const auto wrap=patch(material,1.f,1.f,256.5f,false,true);
        if (!(pile.y==4.f && belt.y==3.25f && drop.y==1.75f && wrap.y==belt.y))
            throw std::runtime_error("Quarry feed or chute speed is wrong, or stockpiles move");
        if (!(std::abs(pile.z-.5f)<.002f && pile.w>.25f && pile.w<.75f &&
              belt.z==1.f && belt.w==1.f && drop.w<.1f))
            throw std::runtime_error("Quarry edges must blend and steep cuts must expose the rock");
    }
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
