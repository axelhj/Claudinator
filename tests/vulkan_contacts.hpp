#pragma once

namespace {
void checkContactShade(const vk::Context& context, const ShaderLoader& load, float scale, bool silhouette=false) {
    constexpr VkExtent2D extent{64, 40}, active{57, 35};
    constexpr std::array format{VK_FORMAT_R32_SFLOAT}, colour{VK_FORMAT_R16G16B16A16_SFLOAT};
    constexpr auto count = extent.width * extent.height;
    std::array<float, count> depth{};
    for (unsigned i = 0; i < count; ++i) {
        const int x = int(i % extent.width);
        float d = x < 46 ? .05f + .001f * float(std::max(0, x - 18)) : .02f;
        if (silhouette) d=.1f/(x<23 ? 2.50f : 2.85f);
        if (unsigned(x) >= active.width || i / extent.width >= active.height) d = .021f;
        depth[i] = std::round(d * 65535.f) / 65535.f;
    }
    const auto patch = vk::BakeTarget::create(context, extent, 1, 1, format, VK_IMAGE_VIEW_TYPE_2D);
    const auto result = vk::BakeTarget::create(context, extent, 1, 1, colour, VK_IMAGE_VIEW_TYPE_2D);
    const auto upload = vk::UploadBuffer::create(context, sizeof(depth), VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    upload->write(std::as_bytes(std::span(depth)));
    std::array<glm::uint64, count> output{};
    const auto readback = vk::UploadBuffer::create(context, sizeof(output), VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    Samplers samples{context.device()};
    const std::array views{patch->view()};
    samples.initialize({{5, views}});
    const auto draws = vk::DrawBindings::create(context, 1, samples.layout);
    const auto shaders = compile(load, "fullscreen.vert", "contact_shade.frag");
    const auto pipeline = vk::GraphicsPipeline::create(context.device(), {result->renderPass(), draws->layout(),
        shaders.vertex, shaders.fragment, {}, {}});
    vk::submitImmediate(context, [&](VkCommandBuffer commands) {
        patch->upload(commands, upload->handle());
        result->record(commands, [&](VkCommandBuffer cmd, std::uint32_t) {
            pipeline->bind(cmd, active);
            samples.bind(cmd, draws->layout());
            vk::DrawUniforms u{};
            u.uSceneSize = {active.width, active.height};
            u.uViewProj[1][1] = -2.f * scale;
            u.uViewProj[2][2] = .000001f;
            u.uViewProj[3][2] = .1f;
            draws->bindScene(cmd, u);
            vkCmdDraw(cmd, 3, 1, 0, 0);
        });
        result->read(commands, 0, readback->handle());
    });
    std::memcpy(output.data(), readback->view().data(), sizeof(output));
    const auto shade = [&](int x, int y) { return glm::unpackHalf4x16(output[y * extent.width + x]).a; };
    if (silhouette) {
        if (!(shade(22,19)<.001f && shade(23,19)>.04f && shade(23,19)<.24f &&
              shade(32,19)<.11f && shade(38,19)<.001f))
            throw std::runtime_error("Contact shading left a dark halo behind a nearby silhouette");
        return;
    }
    if (!(shade(18, 19) > .1f && shade(18, 19) < (scale > 1.f ? .72f : .5f) &&
          shade(31, 19) < .001f && shade(46, 19) < .001f && shade(56, 34) < .001f))
        throw std::runtime_error("Contact shading missed a join or leaked across a gap, plane or viewport edge");
    if (scale > 1.f ? shade(11, 19) < .024f : shade(11, 19) > .001f)
        throw std::runtime_error("Contact support must follow the projected scale");
}

void checkContactShade(const vk::Context& context, const ShaderLoader& load) {
    checkContactShade(context, load, 1.f);
    checkContactShade(context, load, 13.f);
    checkContactShade(context, load, 13.f, true);
}
}
