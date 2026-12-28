#pragma once
#include "material_id.hpp"

namespace {
void checkMasonryBake(const vk::Context& context, const ShaderLoader& load) {
    constexpr std::array finishes{Material::Concrete, Material::Brick, Material::Clapboard, Material::Paving};
    constexpr unsigned size = 512;
    constexpr std::array formats{VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM};
    const auto target = vk::BakeTarget::create(context, size, finishes.size(), 1, formats, VK_IMAGE_VIEW_TYPE_2D_ARRAY);
    const auto readback = vk::UploadBuffer::create(context, finishes.size()*size*size*4, VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    const auto bindings = vk::DrawBindings::create(context, finishes.size());
    const auto shader = compile(load, "fullscreen.vert", "bake_material.frag");
    const auto pipeline = vk::GraphicsPipeline::create(context.device(), {target->renderPass(), bindings->layout(),
        shader.vertex, shader.fragment, {}, {}, false, nullptr, vk::Blend::opaque, 2});
    vk::submitImmediate(context, [&](VkCommandBuffer commands) {
        target->record(commands, [&](VkCommandBuffer cmd, std::uint32_t layer) {
            pipeline->bind(cmd, target->extent());
            vk::DrawUniforms uniforms{};
            uniforms.uSize = size;
            uniforms.uMaterial = int(finishes[layer]);
            bindings->bind(cmd, uniforms);
            vkCmdDraw(cmd, 3, 1, 0, 0);
        });
        target->read(commands, 0, readback->handle());
    });
    const auto pixels = readback->view();
    for (unsigned layer = 0; layer < finishes.size(); ++layer) {
        const auto red = [&](unsigned x, unsigned y) {
            return int(pixels[((layer*size+y)*size+x)*4]);
        };
        double sum = 0, square = 0, edge = 0, interior = 0;
        for (unsigned x = 0; x < size; ++x) {
            edge += std::abs(red(x, 0) - red(x, size-1));
            for (unsigned y = 0; y < size; ++y) {
                const int value = red(x, y);
                sum += value;
                square += value * value;
                if (y) interior += std::abs(value - red(x, y-1));
            }
        }
        const double mean = sum / (size * size);
        const double variance = square / (size * size) - mean * mean;
        if (!(mean > 40. && mean < 240. && variance > 20.))
            throw std::runtime_error("Missing surface contrast in the masonry bake");
        // Board overlaps and brick joints are deliberate. Flat pours should
        // change no more abruptly at a repeat than elsewhere on the slab.
        if ((finishes[layer] == Material::Concrete || finishes[layer] == Material::Paving) &&
            edge > 1.5 * interior / (size-1))
            throw std::runtime_error("Concrete material has a visible seam where the tile repeats");
    }
}
}
