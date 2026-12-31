#pragma once

namespace {
void checkVehicleBends(const vk::Context& context,const ShaderLoader& load) {
    const ShaderLoader test=[&](const std::string& name)->std::optional<std::string> {
        if (name!="bend_test.frag") return load(name);
        return R"(#version 460 core
#include "draw.glsl"
#include "bend.glsl"
layout(location=0) out vec4 result;
void main() {
    int i=int(gl_FragCoord.x);
    vec3 base=vec3(i==0 ? -.4 : i==5 ? 2. : .4,i==4 ? 4. : 0.,i==6 ? -4. : i==7 ? -8. : 0.);
    float rise=i==3 ? .15 : 0.;
    vec3 p=base+vec3(0.,(i==2 || i==3) ? rise : 1.,0.);
    result=vec4(bend(p,base,rise)-p,1.);
}
)";
    };
    constexpr std::array formats{VK_FORMAT_R32G32B32A32_SFLOAT};
    constexpr VkExtent2D extent{8,1};
    const auto target=vk::BakeTarget::create(context,extent,1,1,formats,VK_IMAGE_VIEW_TYPE_2D);
    std::array<glm::vec4,8> offsets{};
    const auto readback=vk::UploadBuffer::create(context,sizeof(offsets),VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    const auto bindings=vk::DrawBindings::create(context,1);
    const auto shader=compile(test,"fullscreen.vert","bend_test.frag");
    const auto pipeline=vk::GraphicsPipeline::create(context.device(),{target->renderPass(),bindings->layout(),
        shader.vertex,shader.fragment,{},{}});
    vk::submitImmediate(context,[&](VkCommandBuffer commands) {
        target->record(commands,[&](VkCommandBuffer cmd,std::uint32_t) {
            pipeline->bind(cmd,extent);
            vk::DrawUniforms u{};
            u.uOffset={-12,4,27};
            u.uTrackCount=1;
            u.uTrackAt[0].value={u.uOffset,4.f};
            u.uTrackBox[0].value={0,1,2,1};
            bindings->bindScene(cmd,u);
            vkCmdDraw(cmd,3,1,0,0);
        });
        target->read(commands,0,readback->handle());
    });
    std::memcpy(offsets.data(),readback->view().data(),sizeof(offsets));
    if (!(offsets[0].x<-.8f && offsets[1].x>.8f && offsets[1].y<-.5f &&
          offsets[6].x>.1f && offsets[6].x<offsets[1].x))
        throw std::runtime_error("Vegetation did not part and recover behind the vehicle");
    for (int i:{2,3,4,5,7})
        if (glm::distance(offsets[i],glm::vec4(0,0,0,1))>.0001f)
            throw std::runtime_error("Vehicle displaced roots, distant vegetation or a plant on another level");
}
}
