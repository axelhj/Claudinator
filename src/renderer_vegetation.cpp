#include "renderer_backend.hpp"

#include "app_window.hpp"
#include "gen/car.hpp"
#include "vulkan_draw.hpp"
#include "vulkan_scene_target.hpp"

cull::Aabb Renderer::Backend::PlantModel::instanceBounds(const gen::InstanceGroup& group, glm::vec2 bend) const {
    const auto extent = glm::max(glm::abs(bounds.min), glm::abs(bounds.max));
    const auto radius = glm::length(glm::vec2(extent.x, extent.z)) * group.maxScale + .05f;
    const auto low = std::min(0.0f, bounds.min.y * group.maxScale);
    const auto high = std::max(0.0f, bounds.max.y * group.maxScale);
    return {group.lo + glm::vec3(-radius - bend.x, low - bend.y, -radius - bend.x),
            group.hi + glm::vec3(radius + bend.x, high, radius + bend.x)};
}

void Renderer::Backend::drawVegetation(VkCommandBuffer commands, const cull::Frustum& frustum,
                                      glm::vec3 eye, glm::dvec3 origin, vk::DrawUniforms& uniforms, int phase,
                                      const std::function<void()>& begin) {
    const float band = 35.0f * vegetationScale;
    const bool alpha = phase >= 0;
    const float near = trees.nearDistance() * vegetationScale;
    const float far = trees.farDistance() * vegetationScale;
    uniforms.uNearTreeFade = {near - band, near + band};
    uniforms.uInstanced = 1;
    (alpha ? alphaPlant : plantPipeline)->bind(commands, appSceneTarget().extent());
    const auto drawSet = [&](const auto& batches, const auto& geometry, bool outgoing) {
        for (const auto& [key, plant] : batches) {
            const auto& cell = geometry.at(key);
            const float incoming = cell.fadeStart ? float(std::clamp((now - *cell.fadeStart) / kFadeSeconds, 0.0, 1.0)) : 1.0f;
            const float visibility = outgoing ? 1.0f - incoming : incoming;
            uniforms.uOffset = glm::vec3(plant.origin - origin);
            const VkBuffer instances = plant.instances->handle();
            constexpr VkDeviceSize offset = 0;
            vkCmdBindVertexBuffers(commands, 1, 1, &instances, &offset);
            const glm::vec3 localEye = eye - uniforms.uOffset;
            const glm::vec2 eyeXZ(localEye.x, localEye.z);
            for (const auto& group : plant.groups) {
                const bool tree = gen::hasImpostor(group.model);
                if (visibility <= 0.0f || (!tree && phase >= 0 && phase != int(outgoing))) continue;
                uniforms.uCellOpacity = tree ? 1.0f : visibility;
                uniforms.uTransitionSide = tree ? -1 : int(outgoing);
                uniforms.uTreeStream = tree && cell.fadeStart
                    ? glm::vec2(incoming, outgoing ? -1.0f : 1.0f) : glm::vec2(0.0f);
                const auto bounds = cull::Aabb{group.lo - glm::vec3(40), group.hi + glm::vec3(40)};
                if (!cull::visible(frustum, bounds.offset(uniforms.uOffset))) continue;
                const glm::vec2 lo(group.lo.x, group.lo.z), hi(group.hi.x, group.hi.z);
                const float distance = glm::length(eyeXZ - glm::clamp(eyeXZ, lo, hi));
                const float end = glm::length(glm::max(glm::abs(eyeXZ - lo), glm::abs(eyeXZ - hi)));
                const bool crop = group.model == gen::Model::CropStalks || group.model == gen::Model::CropHead;
                const bool shrub = group.model >= gen::Model::BushA && group.model <= gen::Model::PalmettoB;
                if ((gen::isGrass(group.model) && distance > (crop ? 250.0f : gen::kGrassFar))
                    || (shrub && distance > 450.0f)
                    || (tree && glm::distance(localEye, glm::clamp(localEye, group.lo, group.hi)) >= gen::kTreeCanopyEnd * vegetationScale))
                    continue;
                uniforms.uPlantVisibility = shrub ? glm::vec2(320.0f, 450.0f) : glm::vec2(0.0f);
                uniforms.uHiddenSlotCount = 0;
                uniforms.uParkedCar = gen::isCar(group.model);
                if (uniforms.uParkedCar) {
                    const auto groupOrigin = plant.origin;
                    for (const auto& hidden : hiddenCars) {
                        const auto slot = glm::vec3(hidden - groupOrigin);
                        if (glm::any(glm::lessThan(slot, group.lo - glm::vec3(.4f)))
                            || glm::any(glm::greaterThan(slot, group.hi + glm::vec3(.4f)))) continue;
                        uniforms.uHiddenSlots[uniforms.uHiddenSlotCount++].value = {glm::vec3(hidden - origin), 0.0f};
                        if (std::size_t(uniforms.uHiddenSlotCount) == uniforms.uHiddenSlots.size()) break;
                    }
                }

                glm::vec2 bendMargin(0.0f);
                if (shrub) {
                    for (int i = 0; i < uniforms.uBendCount; ++i) {
                        const auto bend = uniforms.uBendAt[i].value;
                        const auto base = glm::vec3(bend) - uniforms.uOffset;
                        if (glm::any(glm::lessThan(base, group.lo - glm::vec3(.06f))) ||
                            glm::any(glm::greaterThan(base, group.hi + glm::vec3(.06f)))) continue;
                        const float horizontal = glm::length(uniforms.uBendBy[i].value) * 1.96f;
                        bendMargin = glm::max(bendMargin, {horizontal, .5f * horizontal * horizontal / std::max(.1f, bend.w)});
                    }
                }
                const auto draw = [&](int lod, int mode, float edge) {
                    const bool atlas = tree && lod == 2;
                    const auto& model = plantModels.at({group.model, lod});
                    const auto& mesh = *model.mesh;
                    if (!mesh.count()) return;
                    const auto modelBounds = model.instanceBounds(group, bendMargin);
                    if (!cull::visible(frustum, modelBounds.offset(uniforms.uOffset))) return;
                    if (alpha && tree) {
                        const int first = mode == 2 ? 1 : 0;
                        if ((mode == 0 && !atlas) || phase < first || phase > first + int(atlas || mode == 5)) return;
                        const float run = std::max(0.0f, distance - 1.42f * (group.lo.x - modelBounds.min.x));
                        const float rise = std::max(0.0f, localEye.y - modelBounds.min.y);
                        if (atlas && 3.0f * rise * rise <= run * run) {
                            if (phase > first) return;
                            if (mode == 0 && glm::length(glm::max(glm::abs(localEye - modelBounds.min),
                                glm::abs(localEye - modelBounds.max))) < gen::kTreeCanopyStart * vegetationScale) return;
                        }
                    }
                    const auto first = alpha && mode == 0 && uniforms.uCellOpacity >= .999f ? mesh.translucentOffset() : 0u;
                    if (first == mesh.count()) return;
                    uniforms.uMidTree = tree && lod == 1;
                    uniforms.uFadeMode = mode;
                    uniforms.uFadeRange = mode == 0 ? glm::vec2(0.0f) : glm::vec2(edge - band, edge + band);
                    bindings->bind(commands, uniforms);
                    begin();
                    mesh.draw(commands, first, mesh.count() - first, group.count, group.first);
                    if (!alpha) {
                        stats.plants[0] += group.count;
                        stats.triangles[0] += static_cast<long long>(mesh.count() / 3) * group.count;
                    }
                };
                if (!tree) {
                    draw(plant.lod, 0, 0.0f);
                    continue;
                }
                const bool detailed = distance < near + band;
                const bool medium = end > near - band && distance < far + band;
                const bool coarse = end > far - band;
                if (detailed) draw(0, medium ? 1 : 0, near);
                if (medium) draw(1, detailed && coarse ? 5 : detailed ? 2 : coarse ? 1 : 0, coarse ? far : near);
                if (coarse) draw(2, medium ? 2 : 0, far);
            }
        }
    };
    drawSet(plants, cells, false);
    drawSet(leavingPlants, leaving, true);
}
