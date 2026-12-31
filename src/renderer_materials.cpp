#include "renderer_backend.hpp"

#include "app_window.hpp"
#include "material_id.hpp"
#include "plan.hpp"
#include "vulkan_context.hpp"
#include "vulkan_draw.hpp"
#include "vulkan_shader.hpp"

#include <glm/gtc/packing.hpp>

#include <bit>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <stdexcept>

void Renderer::reloadShaders() {
    auto& b = *backend_;
    const auto load = appShaderLoader(b.shaderDir);
    RendererShaders& active = b;
    RendererShaders previous = std::move(active);
    try {
        b.buildShaders(load);
        reloadTonemap(load);
        b.shadowSamples = {};
    } catch (const std::exception& error) {
        active = std::move(previous);
        if (!active.pipeline) throw;
        // Sky and tree baking temporarily point the shared descriptors at
        // new inputs. Restore the entire sampled set on any failed reload.
        b.bindMaterials();
        std::fprintf(stderr, "Shader reload failed: %s\n", error.what());
    }
}

void Renderer::Backend::bakeMaterials(const ShaderLoader& load) {
    const auto& context = appGraphicsContext();
    std::string log;
    const auto vertex = expandIncludes("fullscreen.vert", load, log);
    if (!vertex) throw std::runtime_error(log);

    const auto pipelineFor = [&](const char* name, const vk::BakeTarget& target, std::uint32_t colors) {
        const auto fragment = expandIncludes(name, load, log);
        if (!fragment) throw std::runtime_error(log);
        const auto linked = vk::compileProgram(*vertex, *fragment, log);
        if (!linked) throw std::runtime_error(log);
        return vk::GraphicsPipeline::create(context.device(), {target.renderPass(), bindings->layout(),
            linked.vertex, linked.fragment, {}, {}, false, nullptr, vk::Blend::opaque, colors});
    };

    constexpr std::array materialFormats{VK_FORMAT_R8G8B8A8_SRGB, VK_FORMAT_R8G8B8A8_UNORM};
    constexpr std::array leafFormat{VK_FORMAT_R8G8_UNORM};
    constexpr std::array hdrFormat{VK_FORMAT_R16G16B16A16_SFLOAT};
    auto nextMaterials = vk::BakeTarget::create(context, 512, kMaterialCount, 10, materialFormats, VK_IMAGE_VIEW_TYPE_2D_ARRAY);
    auto nextLeaves = vk::BakeTarget::create(context, 1024, 32, 11, leafFormat, VK_IMAGE_VIEW_TYPE_2D_ARRAY);
    auto nextCloud = vk::BakeTarget::create(context, 512, 1, 10, hdrFormat, VK_IMAGE_VIEW_TYPE_2D);
    auto nextEnvironment = vk::BakeTarget::create(context, 128, 6, 8, hdrFormat, VK_IMAGE_VIEW_TYPE_CUBE);
    if (!emptyArray) {
        emptyArray = vk::BakeTarget::create(context, 1, 1, 1, materialFormats, VK_IMAGE_VIEW_TYPE_2D_ARRAY);
        vk::submitImmediate(context, [&](VkCommandBuffer commands) {
            const auto clear = [](VkCommandBuffer, std::uint32_t) {};
            emptyArray->record(commands, clear);
        });
    }

    auto materialProgram = pipelineFor("bake_material.frag", *nextMaterials, 2);
    auto leafProgram = pipelineFor("bake_leaves.frag", *nextLeaves, 1);
    auto cloudProgram = pipelineFor("bake_clouds.frag", *nextCloud, 1);
    auto environmentProgram = pipelineFor("bake_sky.frag", *nextEnvironment, 1);
    writeTexture(8, linearSampler, nextCloud->view());
    constexpr int shLevel = 2, shSize = 128 >> shLevel;
    auto readback = vk::UploadBuffer::create(context, 6 * shSize * shSize * 8, VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    bindings->reset();
    vk::submitImmediate(context, [&](VkCommandBuffer commands) {
        const auto bake = [&](const vk::BakeTarget& target, const vk::GraphicsPipeline& program) {
            target.record(commands, [&](VkCommandBuffer cmd, std::uint32_t layer) {
                vk::DrawUniforms draw{};
                draw.uSize = int(target.extent().width);
                draw.uMaterial = draw.uLayer = draw.uFace = int(layer);
                program.bind(cmd, target.extent());
                bindings->bind(cmd, draw);
                vkCmdDraw(cmd, 3, 1, 0, 0);
            });
        };
        bake(*nextMaterials, *materialProgram);
        bake(*nextLeaves, *leafProgram);
        bake(*nextCloud, *cloudProgram);
        vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, bindings->layout(),
                                0, 1, &shadowSet, 0, nullptr);
        bake(*nextEnvironment, *environmentProgram);
        nextEnvironment->read(commands, shLevel, readback->handle());
    });

    std::vector<glm::vec4> texels(6 * shSize * shSize);
    const auto bytes = readback->view();
    for (std::size_t i = 0; i < texels.size(); ++i)
        for (std::size_t c = 0; c < 4; ++c) {
            std::uint16_t half = 0;
            std::memcpy(&half, bytes.data() + (4 * i + c) * sizeof(half), sizeof(half));
            texels[i][c] = glm::unpackHalf1x16(half);
        }
    irradiance = sh::toIrradiance(sh::project(texels, shSize));
    materials = std::move(nextMaterials);
    leaves = std::move(nextLeaves);
    cloudMap = std::move(nextCloud);
    environment = std::move(nextEnvironment);
    bindMaterials();
    bakeTrees(load);
}

void Renderer::Backend::bindMaterials() {
    writeTexture(8, linearSampler, cloudMap->view());
    writeTexture(8, linearSampler, cloudMap->view(), compositeSet);
    writeTexture(2, linearSampler, environment->view());
    writeTexture(2, linearSampler, environment->view(), compositeSet);
    writeTexture(3, linearSampler, materials->view(0));
    writeTexture(4, linearSampler, materials->view(1));
    if (impostors) writeTexture(6, clampSampler, impostors->view());
    writeTexture(9, linearSampler, leaves->view());
    writeTexture(13, clampSampler, parks ? parks->view() : emptyArray->view(0));
}

void Renderer::Backend::bakeTrees(const ShaderLoader& load) {
    const auto& context = appGraphicsContext();
    std::string log;
    const auto setupStart = std::chrono::steady_clock::now();
    constexpr int views = 17;
    constexpr std::array treeFormat{VK_FORMAT_R8G8B8A8_SRGB};
    auto atlas = vk::BakeTarget::create(context, 256, views * gen::kFirstBush, 9,
                                       treeFormat, VK_IMAGE_VIEW_TYPE_2D_ARRAY, VK_FORMAT_D16_UNORM);
    if (!treeBakePipeline) {
        const auto treeVertex = expandIncludes("pbr.vert", load, log);
        const auto treeFragment = expandIncludes("bake_impostor.frag", load, log);
        if (!treeVertex || !treeFragment) throw std::runtime_error(log);
        const auto treeShaders = vk::compileProgram(*treeVertex, *treeFragment, log);
        if (!treeShaders) throw std::runtime_error(log);
        treeBakePipeline = vk::GraphicsPipeline::create(context.device(), {atlas->renderPass(),
            bindings->layout(), treeShaders.vertex, treeShaders.fragment, std::span(&vk::kPackedBinding, 1),
            vk::kPackedAttributes, true, nullptr, vk::Blend::opaque, 1});
    }
    std::array<gen::ImpostorFrame, gen::kFirstBush> frames{};
    std::array<std::unique_ptr<vk::PackedMesh>, gen::kFirstBush> trees;
    for (int model = 0; model < gen::kFirstBush; ++model) {
        const auto vertices = gen::plantMesh(gen::Model(model), 0, treeLook);
        frames[model] = gen::impostorFrame(vertices);
        trees[model] = vk::PackedMesh::create(context, pack::indexed(vertices));
    }
    bindings->reset();
    const auto bakeStart = std::chrono::steady_clock::now();
    vk::submitImmediate(context, [&](VkCommandBuffer commands) {
        vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, bindings->layout(),
                                0, 1, &shadowSet, 0, nullptr);
        atlas->record(commands, [&](VkCommandBuffer cmd, std::uint32_t layer) {
            const auto model = layer / views;
            const auto& frame = frames[model];
            const bool top = layer % views == views-1;
            const float a = float(layer % views) * 6.2831853f / (views-1);
            const float r = frame.radius;
            const float h = frame.top - frame.bottom;
            const float mid = 0.5f * (frame.top + frame.bottom);
            const auto view = top ? glm::lookAtRH(glm::vec3(0, frame.top + 10, 0),
                                                   glm::vec3(0, frame.bottom, 0), glm::vec3(0, 0, -1))
                                  : glm::lookAtRH(glm::vec3(std::sin(a)*(r+10), mid, std::cos(a)*(r+10)),
                                                   glm::vec3(0, mid, 0), glm::vec3(0, 1, 0));
            const float vertical = top ? r : h * .5f;
            const float far = top ? h + 20.0f : 2.0f * r + 20.0f;
            vk::DrawUniforms draw{};
            draw.uViewProj = glm::orthoRH_ZO(-r, r, -vertical, vertical, far, .1f) * view;
            draw.uModel = glm::mat4(1);
            draw.uTint = glm::vec3(1);
            const auto basis = top ? glm::mat3({1, 0, 0}, {0, 0, 1}, {0, -1, 0}) : glm::mat3(view);
            for (int column = 0; column < 3; ++column) draw.uBakeView[column].value = basis[column];
            treeBakePipeline->bind(cmd, atlas->extent());
            bindings->bind(cmd, draw);
            trees[model]->draw(cmd, 0, trees[model]->count());
        });
    });
    const auto baked = std::chrono::steady_clock::now();
    stats.treeSetupMs = std::chrono::duration<double, std::milli>(bakeStart-setupStart).count();
    stats.treeBakeMs = std::chrono::duration<double, std::milli>(baked-bakeStart).count();
    impostors = std::move(atlas);
    writeTexture(6, clampSampler, impostors->view(0));
    writeTexture(7, clampSampler, emptyArray->view(0));
}

void Renderer::setLandscape(const town::Plan& plan) {
    const auto atlas = plan.parkAtlas();
    auto& b = *backend_;
    const auto& context = appGraphicsContext();
    b.showrooms=plan.showrooms();
    b.parkLayers = int(atlas.bounds.size());
    if (!b.parkLayers) {
        b.writeTexture(13, b.clampSampler, b.emptyArray->view());
        b.bindings->setParkBounds(nullptr);
        b.parks.reset();
        b.parkBounds.reset();
        return;
    }
    constexpr std::array format{VK_FORMAT_R8G8_UNORM};
    constexpr unsigned size = town::ParkAtlas::kSide;
    auto image = vk::BakeTarget::create(context, size, unsigned(b.parkLayers), std::bit_width(size),
                                        format, VK_IMAGE_VIEW_TYPE_2D_ARRAY);
    auto staging = vk::UploadBuffer::create(context, atlas.coverage.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    staging->write(std::as_bytes(std::span(atlas.coverage)));
    vk::submitImmediate(context, [&](VkCommandBuffer cmd) { image->upload(cmd, staging->handle()); });
    const auto bounds = std::as_bytes(std::span(atlas.bounds));
    auto buffer = vk::UploadBuffer::create(context, bounds.size(), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    buffer->write(bounds);
    b.writeTexture(13, b.clampSampler, image->view());
    b.bindings->setParkBounds(buffer.get());
    b.parks = std::move(image);
    b.parkBounds = std::move(buffer);
}

glm::vec4 Renderer::Backend::forestTone() const {
    glm::vec4 forest(1.f);
    switch (treeLook.season) {
        case gen::TreeSeason::Spring: forest={1.31f,1.15f,.89f,.92f}; break;
        case gen::TreeSeason::Autumn: forest={1.82f,.81f,.59f,1.f}; break;
        case gen::TreeSeason::Winter: forest={.88f,.76f,.95f,.71f}; break;
        case gen::TreeSeason::Summer: break;
    }
    if (debugOff & kNoForestView) {
        if (treeLook.young()) forest.w*=.65f;
    } else {
        if (treeLook.season==gen::TreeSeason::Autumn) forest={1.78f,.62f,.35f,1.f};
        if (treeLook.season==gen::TreeSeason::Winter) forest={.74f,.62f,.72f,.71f};
    }
    return forest;
}
