#include "renderer_parked.hpp"
#include "renderer_bends.hpp"
#include "plant_shadows.hpp"
#include "renderer_backend.hpp"
#include "app_window.hpp"
#include "vulkan_context.hpp"
#include "vulkan_draw.hpp"
Renderer::Backend::~Backend() {
    if (gpuQueries) vkDestroyQueryPool(shadowDevice, gpuQueries, nullptr);
    shadowPipeline.reset();
    plantShadowPipeline.reset();
    skyPipeline.reset();
    marchPipeline.reset();
    blurPipeline.reset();
    upPipeline.reset();
    oceanPipeline.reset();
    additiveEffects.reset();
    particlePipeline.reset();
    plantPipeline.reset();
    pipeline.reset();
    groundBackupPipeline.reset();
    skinPipeline.reset();
    skinShadowPipeline.reset();
    contacts.reset();
    alphaComposite.reset();
    barkOpaque.reset(); barkAlpha.reset();
    leafOpaque.reset(); leafAlpha.reset();
    atlasOpaque.reset(); atlasAlpha.reset();
    alphaRoots.reset(); alphaPlant.reset();
    alphaMesh.reset();
    if (alphaPipelineLayout) vkDestroyPipelineLayout(shadowDevice, alphaPipelineLayout, nullptr);
    if (alphaPool) vkDestroyDescriptorPool(shadowDevice, alphaPool, nullptr);
    if (alphaLayout) vkDestroyDescriptorSetLayout(shadowDevice, alphaLayout, nullptr);
    bindings.reset();
    if (shadowPool) vkDestroyDescriptorPool(shadowDevice, shadowPool, nullptr);
    if (shadowSampler) vkDestroySampler(shadowDevice, shadowSampler, nullptr);
    if (linearSampler) vkDestroySampler(shadowDevice, linearSampler, nullptr);
    if (clampSampler) vkDestroySampler(shadowDevice, clampSampler, nullptr);
    if (compareSampler) vkDestroySampler(shadowDevice, compareSampler, nullptr);
    if (shadowLayout) vkDestroyDescriptorSetLayout(shadowDevice, shadowLayout, nullptr);
}
void Renderer::Backend::initShadow() {
    const auto& context = appGraphicsContext();
    shadowDevice = context.device();
    for (auto& target : shadows)
        target = vk::SceneTarget::create(context, {shadow::kMapSize, shadow::kMapSize}, false, VK_FORMAT_R16_SFLOAT);
    std::uint32_t count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(context.physicalDevice(), &count, nullptr);
    std::vector<VkQueueFamilyProperties> families(count);
    vkGetPhysicalDeviceQueueFamilyProperties(context.physicalDevice(), &count, families.data());
    if (const auto bits = families.at(context.queueFamily()).timestampValidBits) {
        VkPhysicalDeviceProperties properties{};
        vkGetPhysicalDeviceProperties(context.physicalDevice(), &properties);
        timing.sparseDevice=std::string_view(properties.deviceName).starts_with("Apple M");
        timestampMs = properties.limits.timestampPeriod * 1.0e-6f;
        timestampMask = bits == 64 ? ~std::uint64_t{0} : (std::uint64_t{1} << bits) - 1;
        VkQueryPoolCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
        info.queryType = VK_QUERY_TYPE_TIMESTAMP;
        info.queryCount = 2 * Renderer::kGpuSections;
        vk::require(vkCreateQueryPool(shadowDevice, &info, nullptr, &gpuQueries), "vkCreateQueryPool");
    }

    constexpr std::array slots{1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u, 10u, 11u, 12u, 13u, 14u, 15u, 16u, 17u, 18u};
    std::array<VkDescriptorSetLayoutBinding, slots.size()> binding{};
    for (std::size_t i = 0; i < slots.size(); ++i)
        binding[i] = {slots[i], VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo layout{};
    layout.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layout.bindingCount = std::uint32_t(binding.size());
    layout.pBindings = binding.data();
    vk::require(vkCreateDescriptorSetLayout(shadowDevice, &layout, nullptr, &shadowLayout),
                "vkCreateDescriptorSetLayout");

    const VkDescriptorPoolSize poolSize{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 3 * std::uint32_t(binding.size())};
    VkDescriptorPoolCreateInfo pool{};
    pool.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pool.maxSets = 3;
    pool.poolSizeCount = 1;
    pool.pPoolSizes = &poolSize;
    vk::require(vkCreateDescriptorPool(shadowDevice, &pool, nullptr, &shadowPool), "vkCreateDescriptorPool");

    VkDescriptorSetAllocateInfo alloc{};
    alloc.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    alloc.descriptorPool = shadowPool;
    alloc.descriptorSetCount = 1;
    alloc.pSetLayouts = &shadowLayout;
    vk::require(vkAllocateDescriptorSets(shadowDevice, &alloc, &shadowSet), "vkAllocateDescriptorSets");
    vk::require(vkAllocateDescriptorSets(shadowDevice, &alloc, &blurSet), "vkAllocateDescriptorSets (cloud blur)");
    vk::require(vkAllocateDescriptorSets(shadowDevice, &alloc, &compositeSet), "vkAllocateDescriptorSets (scene composite)");

    VkSamplerCreateInfo sampler{};
    sampler.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sampler.magFilter = VK_FILTER_NEAREST;
    sampler.minFilter = VK_FILTER_NEAREST;
    sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    vk::require(vkCreateSampler(shadowDevice, &sampler, nullptr, &shadowSampler), "vkCreateSampler");

    sampler.magFilter = sampler.minFilter = VK_FILTER_LINEAR;
    sampler.compareEnable = VK_TRUE;
    sampler.compareOp = VK_COMPARE_OP_GREATER_OR_EQUAL;
    vk::require(vkCreateSampler(shadowDevice, &sampler, nullptr, &compareSampler), "vkCreateSampler (shadow)");
    sampler.compareEnable = VK_FALSE;
    sampler.magFilter = sampler.minFilter = VK_FILTER_LINEAR;
    sampler.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sampler.maxLod = VK_LOD_CLAMP_NONE;
    vk::require(vkCreateSampler(shadowDevice, &sampler, nullptr, &linearSampler), "vkCreateSampler (materials)");
    sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    vk::require(vkCreateSampler(shadowDevice, &sampler, nullptr, &clampSampler), "vkCreateSampler (atlas)");
    writeTexture(1, compareSampler, shadows[0]->depth());
    writeTexture(15, shadowSampler, shadows[0]->color());
    writeTexture(16, compareSampler, shadows[1]->depth());
    writeTexture(17, shadowSampler, shadows[1]->color());
    coverage = vk::Texture2D::create(context, {kCoverageSize, kCoverageSize}, VK_FORMAT_R16_UINT);
    writeTexture(12, shadowSampler, coverage->view());
    constexpr std::array farFormat{VK_FORMAT_R8_UINT};
    farCoverage = vk::BakeTarget::create(context, kFarCoverageSize, std::uint32_t(farOrigins.size()), 1,
                                         farFormat, VK_IMAGE_VIEW_TYPE_2D_ARRAY);
    writeTexture(14, shadowSampler, farCoverage->view());
}

void Renderer::Backend::writeTexture(std::uint32_t binding, VkSampler sampler, VkImageView view, VkDescriptorSet set) {
    const VkDescriptorImageInfo image{sampler, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet write{};
    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet = set ? set : shadowSet;
    write.dstBinding = binding;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    write.pImageInfo = &image;
    vkUpdateDescriptorSets(shadowDevice, 1, &write, 0, nullptr);
}
void Renderer::Backend::timestamp(VkCommandBuffer commands, Renderer::GpuSection section, bool end) const {
    if (queriesReady)
        vkCmdWriteTimestamp(commands, end ? VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                            gpuQueries, 2 * section + unsigned(end));
}

void Renderer::Backend::collectGpuTimes() {
    if (!queriesReady) { stats.gpuMs.fill(0.f); return; }
    std::array<std::array<std::uint64_t, 2>, 2 * Renderer::kGpuSections> result{};
    const auto status = vkGetQueryPoolResults(shadowDevice, gpuQueries, 0,
        std::uint32_t(result.size()), sizeof(result), result.data(), sizeof(result[0]),
        VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WITH_AVAILABILITY_BIT);
    if (status != VK_NOT_READY) vk::require(status, "vkGetQueryPoolResults");
    for (std::size_t section = 0; section < stats.gpuMs.size(); ++section) {
        const auto begin = result[section * 2], end = result[section * 2 + 1];
        stats.gpuMs[section] = begin[1] && end[1]
            ? float((end[0] - begin[0]) & timestampMask) * timestampMs : 0.0f;
    }
}

void Renderer::Backend::updateCoverage(glm::dvec3 eye) {
    const auto cell = grid::cellAt(eye.x, eye.z);
    const glm::ivec2 origin = glm::ivec2(cell.x, cell.z) - kCoverageSize / 2;
    const bool wasFading = nearFading;
    if (!coverageDirty && !wasFading && origin == coverageOrigin) return;

    coverageOrigin = origin;
    nearFading = false;
    for (auto& [key, tile] : far) {
        (void)key;
        tile.samplesNearFade = false;
    }
    std::array<std::uint16_t, kCoverageSize * kCoverageSize> mask{};
    const auto writeMask = [&](const MeshDraw& mesh) {
        if (!mesh.mesh->count()) return;
        const auto coord = grid::cellAt(mesh.origin.x, mesh.origin.z);
        const auto relative = glm::ivec2(coord.x, coord.z) - origin;
        if (relative.x < 0 || relative.y < 0 || relative.x >= kCoverageSize || relative.y >= kCoverageSize) return;
        std::uint16_t weight = 255;
        if ((mesh.replacesFar || mesh.retiring) && mesh.fadeStart) {
            const double progress = std::clamp((now - *mesh.fadeStart) / kFadeSeconds, 0.0, 1.0);
            weight = std::uint16_t((mesh.retiring ? 1.0 - progress : progress) * 255.0);
            nearFading = true;
            for (std::size_t level = 0; level < world::kFarTile.size(); ++level) {
                const auto at = glm::ivec2(glm::floor(glm::dvec2(mesh.origin.x, mesh.origin.z) / world::kFarTile[level]));
                const auto tile = far.find(world::FarTile{int(level), at.x, at.y}.key());
                if (tile != far.end()) tile->second.samplesNearFade = true;
            }
        }
        const std::uint16_t flags = mesh.retiring ? 0x500 : 0x300;
        mask[std::size_t(relative.y * kCoverageSize + relative.x)] = flags | weight;
    };
    for (const auto& [key, mesh] : cells) {
        (void)key;
        writeMask(mesh);
    }
    for (const auto& [key, mesh] : leaving) {
        (void)key;
        if (mesh.retiring) writeMask(mesh);
    }
    const auto bytes = std::as_bytes(std::span(mask));
    if (!coverageUpload)
        coverageUpload = vk::UploadBuffer::create(appGraphicsContext(), bytes.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    coverageUpload->write(bytes);
    coveragePending = true;
    coverageDirty = false;
}

void Renderer::Backend::updateFarCoverage(glm::dvec2 eye) {
    constexpr std::size_t levels = world::kFarTile.size();
    constexpr std::size_t area = kFarCoverageSize * kFarCoverageSize;
    const auto tileAt = [](glm::dvec2 at, std::size_t level) {
        return glm::ivec2(glm::floor(at / world::kFarTile[level]));
    };
    auto origins = farOrigins;
    for (std::size_t level = 0; level < levels; ++level)
        origins[level] = tileAt(eye, level) - kFarCoverageSize / 2;

    const bool animated = std::any_of(far.begin(), far.end(), [](const auto& entry) {
        return entry.second.fadeStart.has_value();
    });
    if (!farCoverageDirty && !animated && origins == farOrigins) return;

    std::erase_if(far, [&](const auto& entry) {
        const auto& item = entry.second;
        if (!item.retiring || now - *item.fadeStart < kFarFadeSeconds) return false;
        const auto level = std::size_t(item.lod);
        const glm::dvec2 start(item.origin.x, item.origin.z);
        const auto coord = tileAt(start, level);
        return std::none_of(far.begin(), far.end(), [&](const auto& candidate) {
            const auto& child = candidate.second;
            return child.lod < item.lod && !child.retiring && child.fadeStart
                && now - *child.fadeStart < kFarFadeSeconds
                && tileAt({child.origin.x, child.origin.z}, level) == coord;
        });
    });

    std::array<std::uint8_t, levels * area> mask{};
    for (auto& [key, item] : far) {
        (void)key;
        item.samplesFarFade = false;
    }
    for (auto& [key, item] : far) {
        (void)key;
        const auto level = std::size_t(item.lod);
        const glm::dvec2 start(item.origin.x, item.origin.z);
        const auto relative = tileAt(start, level) - origins[level];
        if (!item.retiring && item.fadeStart && now - *item.fadeStart >= kFarFadeSeconds) item.fadeStart.reset();
        if (relative.x < 0 || relative.y < 0 || relative.x >= kFarCoverageSize || relative.y >= kFarCoverageSize)
            continue;
        const double progress = item.fadeStart ? glm::smoothstep(0.0, kFarFadeSeconds, now - *item.fadeStart) : 1.0;
        const auto weight = std::uint8_t(std::clamp((item.retiring ? 1.0 - progress : progress) * 255.0, 1.0, 255.0));
        mask[level * area + std::size_t(relative.y * kFarCoverageSize + relative.x)] = weight;
        if (weight == 255) continue;

        for (auto ancestorLevel = level + 1; ancestorLevel < levels; ++ancestorLevel) {
            const auto at = tileAt(start, ancestorLevel);
            const auto parent = far.find(world::FarTile{int(ancestorLevel), at.x, at.y}.key());
            if (parent == far.end()) continue;
            const auto inMask = at - origins[ancestorLevel];
            if (inMask.x < 0 || inMask.y < 0 || inMask.x >= kFarCoverageSize || inMask.y >= kFarCoverageSize) continue;
            item.samplesFarFade = parent->second.samplesFarFade = true;
        }
    }

    if (!farCoverageUpload)
        farCoverageUpload = vk::UploadBuffer::create(appGraphicsContext(), mask.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    farCoverageUpload->write(std::as_bytes(std::span(mask)));
    farCoveragePending = true;
    farOrigins = origins;
    farCoverageDirty = false;
}

void Renderer::Backend::recordCoverage(VkCommandBuffer commands) {
    if (coveragePending) {
        coverage->recordUpload(commands, *coverageUpload);
        coveragePending = false;
    }
    if (farCoveragePending) {
        farCoverage->upload(commands, farCoverageUpload->handle());
        farCoveragePending = false;
    }
}

void Renderer::Backend::drawShadows(VkCommandBuffer commands,
    const std::array<shadow::Cascade, shadow::kCascades>& cascades, const shadow::Sample& view, unsigned refresh) {
    const auto& [origin, localEye, forward, lens, time, terrainTime, terrainExpiry, source] = view;
    timestamp(commands, Renderer::kGpuShadows, false);
    const auto originCell = grid::cellAt(origin.x, origin.z);
    const glm::ivec2 nearMaskOrigin = coverageOrigin - glm::ivec2(originCell.x, originCell.z);
    for (int i = 0; i < shadow::kCascades; ++i) {
        if (!(refresh & (1u << i))) continue;
        shadowSamples[i] = view;
        stats.shadowSkipped[i]=0;
        vehicleCasters.stamp(i,view,cascades[i]);
        const auto& target = *shadows[i];
        target.record(commands, {}, [&](VkCommandBuffer cmd) {
            if (debugOff & Renderer::kNoShadows) return;
            const float near = shadow::kSplits[i] * (i == 0 ? 1.0f : .85f);
            const float farDepth = shadow::kSplits[i + 1];
            const auto corners = shadow::sliceCorners(localEye, forward, lens.y, lens.x, near, farDepth);
            glm::vec2 lo(1.0f), hi(-1.0f);
            for (const auto& position : corners) {
                const auto light = glm::vec2(cascades[i].viewProj * glm::vec4(position, 1.0f));
                lo = glm::min(lo, light);
                hi = glm::max(hi, light);
            }
            lo = glm::max(glm::vec2(-1.0f), lo - .08f);
            hi = glm::min(glm::vec2(1.0f), hi + .08f);
            const auto size = target.extent();
            const glm::vec2 pixels(size.width, size.height);
            const glm::ivec2 first(glm::floor((lo * .5f + .5f) * pixels));
            const glm::ivec2 last(glm::ceil((hi * .5f + .5f) * pixels));
            const VkRect2D scissor{{first.x, first.y}, {unsigned(last.x - first.x), unsigned(last.y - first.y)}};
            const auto bind = [&](const vk::GraphicsPipeline& pipeline) {
                pipeline.bind(cmd, size);
                vkCmdSetScissor(cmd, 0, 1, &scissor);
            };
            const glm::vec2 scale = 2.0f / (hi - lo), offset = -(hi + lo) / (hi - lo);
            const glm::mat4 crop{scale.x, 0, 0, 0, 0, scale.y, 0, 0, 0, 0, 1, 0, offset.x, offset.y, 0, 1};
            const cull::ShadowVolume frustum(cull::frustum(crop * cascades[i].viewProj,true),corners,source,
                                               farDepth,cascades[i].texelWorld,!(debugOff&Renderer::kNoStreetCull));
            vk::DrawUniforms uniforms{};
            writeFenceHoles(uniforms,origin);
            uniforms.uLightViewProj = cascades[i].viewProj;
            uniforms.uModel = glm::mat4(1);
            uniforms.uEye = localEye;
            uniforms.uRenderOrigin = {float(origin.x), float(origin.z)};
            uniforms.uFarMask = {nearMaskOrigin, 0};
            for (std::size_t level = 0; level < farOrigins.size(); ++level)
                uniforms.uFarTileOrigins[level].value = farOrigins[level];
            uniforms.uFacing = source;
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, bindings->layout(),
                                    0, 1, &shadowSet, 0, nullptr);
            const auto drawMeshes = [&](const auto& meshes, bool distant, bool oldGround=false) {
                for (const auto& [key, item] : meshes) {
                    uniforms.uTerrainMorph = distant ? -1.f : terrainMorph(key,item,oldGround);
                    if (oldGround && uniforms.uTerrainMorph<0.f) continue;
                    uniforms.uOffset = glm::vec3(item.origin - origin);
                    if (!item.mesh->count() || !cull::visible(frustum,item.bounds.offset(uniforms.uOffset),uniforms.uTerrainMorph>0.f)) continue;
                    if (distant) {
                        uniforms.uFarTileLevel = item.lod;
                        uniforms.uFarMask.z = item.lod + 1;
                    }
                    const auto first=uniforms.uTerrainMorph < -1.f ? item.mesh->groundCount() : 0u;
                    const auto end=oldGround ? item.mesh->groundCount() : item.mesh->count();
                    if (first>=end) continue;
                    if (uniforms.uTerrainMorph>=0.f) shadowSamples[i].trackTerrain(*item.fadeStart+kFadeSeconds);
                    bindings->bindScene(cmd, uniforms);
                    drawShadowCell(cmd,item,frustum,uniforms.uOffset,first,end,i,cascades[i].texelWorld);
                }
            };
            bind(*shadowPipeline);
            drawMeshes(cells, false);
            drawMeshes(leaving, false, true);
            drawMeshes(far, true);
            uniforms.uTerrainMorph = -1.f;
            uniforms.uFarMask.z = 0;
            uniforms.uFarTileLevel = -1;
            const auto drawActors = [&](const auto& list) {
                for (const auto& actor : list) {
                    uniforms.uOffset = glm::vec3(actor.origin - origin);
                    if (!actor.aircraft && glm::distance(uniforms.uOffset,localEye)>shadow::kSplits[i+1]+30.f) continue;
                    if (!actor.visibleIn(frustum.box, uniforms.uOffset)) continue;
                    uniforms.uModel = actor.transform;
                    bindings->bindScene(cmd, uniforms);
                    actor.mesh->draw(cmd, 0, actor.mesh->count());
                }
            };
            drawActors(actors);
            drawActors(fences);
            uniforms.uModel = glm::mat4(1);
            bind(*skinShadowPipeline);
            drawCharacters(cmd, frustum.box, origin, uniforms, true);
            uniforms.uInstanced = 1;
            bind(*plantShadowPipeline);
            for (const auto& [key, cell] : plants) {
                uniforms.uOffset = glm::vec3(cell.origin - origin);
                if (!cull::visible(frustum.box,cell.bounds.offset(uniforms.uOffset))) continue;
                const int tracks=vegetation::tracks(uniforms,bends,cell.origin,origin);
                const VkBuffer instances = cell.instances->handle();
                constexpr VkDeviceSize offset = 0;
                vkCmdBindVertexBuffers(cmd, 1, 1, &instances, &offset);
                const auto visible=[&](const gen::InstanceGroup& group,int lod) {
                    const auto& model=plantModel(group.model,lod);
                    const bool dynamic=gen::flexible(group.model) || gen::isCar(group.model);
                    return model.mesh->count() && cull::visible(frustum,model.instanceBounds(group).offset(uniforms.uOffset),dynamic);
                };
                const auto emit=[&](const gen::InstanceGroup& group,int lod,bool bindSlots) {
                    const int active=gen::flexible(group.model) ? tracks : 0;
                    if (bindSlots || active!=uniforms.uTrackCount) {
                        uniforms.uTrackCount=active;
                        parkedSlots(uniforms,group,cell.origin,origin,hiddenCars);
                        bindings->bindScene(cmd,uniforms);
                    }
                    const auto& mesh=*plantModel(group.model,lod).mesh;
                    mesh.draw(cmd,0,mesh.count(),group.count,group.first);
                    stats.plantLoad.add(PlantLoad::Shadows,PlantLoad::layer(group.model,lod),mesh.count(),group.count);
                    stats.plants[1+i]+=group.count;
                };
                tree_batch::shadows(cell.groups,localEye-uniforms.uOffset,cell.lod,visible,emit);
            }
        });
    }
    timestamp(commands, Renderer::kGpuShadows, true);
}
