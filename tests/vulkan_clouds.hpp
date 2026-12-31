#pragma once

namespace {
void checkCloudBake(const vk::Context& context, const ShaderLoader& load) {
    constexpr VkExtent2D size{64,64};
    constexpr std::array formats{VK_FORMAT_R16G16B16A16_SFLOAT};
    std::array<glm::uint64,size.width*size.height> pixels{};
    const auto target=vk::BakeTarget::create(context,size,1,1,formats,VK_IMAGE_VIEW_TYPE_2D);
    const auto readback=vk::UploadBuffer::create(context,sizeof(pixels),VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    const auto bindings=vk::DrawBindings::create(context,1);
    // Compare identical wind-shifted columns on opposite sides of both
    // wrap boundaries. Include all four channels used by the cloud march.
    const ShaderLoader variants=[&](const std::string& name)->std::optional<std::string> {
        if (name!="cloud_wrap.frag") return load(name);
        return R"glsl(#version 460 core
#define main bakeCloud
#include "bake_clouds.frag"
#undef main
void main() {
    vec2 uv=vNdc*.5+.5;
    vec4 a=cloudColumn(uv), b=cloudColumn(uv+vec2(-1.,1.));
    vec4 d=abs(a-b);
    oCoverage=vec4(a.r,a.b,a.a,max(max(d.x,d.y),max(d.z,d.w)));
}
)glsl";
    };
    const auto shader=compile(variants,"fullscreen.vert","cloud_wrap.frag");
    const auto pipeline=vk::GraphicsPipeline::create(context.device(),{target->renderPass(),bindings->layout(),
        shader.vertex,shader.fragment,{},{}});
    vk::submitImmediate(context,[&](VkCommandBuffer commands) {
        target->record(commands,[&](VkCommandBuffer cmd,std::uint32_t) {
            pipeline->bind(cmd,size);
            vk::DrawUniforms u{};
            bindings->bind(cmd,u);
            vkCmdDraw(cmd,3,1,0,0);
        });
        target->read(commands,0,readback->handle());
    });
    std::memcpy(pixels.data(),readback->view().data(),sizeof(pixels));
    float cover=0.f;
    float erosion=0.f;
    for (auto pixel:pixels) {
        const auto p=glm::unpackHalf4x16(pixel);
        if (!(p.a<.004f && p.r>=0.f && p.r<=1.f && p.g>.1f && p.g<=1.f && p.b>=0.f && p.b<=1.f))
            throw std::runtime_error("Cloud bake exceeded its domain or failed to wrap across the wind seam");
        cover+=p.r;
        erosion+=std::abs(p.b-.5f);
    }
    const float count=float(pixels.size());
    if (!(cover>.04f*count && cover<.67f*count && erosion>.06f*count && erosion<.30f*count))
        throw std::runtime_error("Cloud map lost its gaps, coverage or small-scale erosion detail");
}
}
