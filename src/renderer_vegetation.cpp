#include "renderer_backend.hpp"
#include "app_window.hpp"
#include "renderer_parked.hpp"
#include "renderer_bends.hpp"
#include "gen/grass.hpp"
#include "tree_batch.hpp"
#include "vulkan_draw.hpp"
#include "vulkan_scene_target.hpp"

#include <cstring>

cull::Aabb Renderer::Backend::PlantModel::instanceBounds(const gen::InstanceGroup& group, glm::vec2 bend) const {
    const auto extent = glm::max(glm::abs(bounds.min), glm::abs(bounds.max));
    const auto radius = glm::length(glm::vec2(extent.x, extent.z)) * group.maxScale + .05f;
    const auto low = std::min(0.0f, bounds.min.y * group.maxScale);
    const auto high = std::max(0.0f, bounds.max.y * group.maxScale);
    return {group.lo + glm::vec3(-radius - bend.x, low - bend.y, -radius - bend.x),
            group.hi + glm::vec3(radius + bend.x, high, radius + bend.x)};
}

void Renderer::stageHills(unsigned material) {
    backend_->debugOff = (backend_->debugOff & ~kMountainStyle) | ((material & 15u) << 8);
}

void Renderer::stageTrees(int lod, VkQueryPool query, bool pipeline, bool roots) {
    backend_->stageRoots = roots;
    backend_->stageLod = lod;
    backend_->stageQuery = query;
    backend_->stagePipeline = pipeline;
}

void Renderer::Backend::drawVegetation(VkCommandBuffer commands, const cull::Frustum& frustum,
                                      glm::vec3 eye, glm::dvec3 origin, vk::DrawUniforms& uniforms, int phase,
                                      const std::function<void()>& begin) {
    const float band = 16.0f * vegetationScale;
    const bool alpha = phase >= 0;
    const auto pass=alpha ? PlantLoad::Alpha : PlantLoad::Solid;
    stats.treeMeshRadius=trees.meshRadius(vegetationScale,treeAltitude);
    const float near=stats.treeMeshRadius+band;
    const auto crownFlight=tree_batch::flightBlend(treeAltitude);
    const auto viewer=treeViewer ? glm::vec3(*treeViewer-origin) : eye;
    // Even the very short forest trial must finish the mesh fade before
    // starting the transition between the two cached views.
    const float far=std::max(trees.farDistance()*vegetationScale,near+2.f*band);
    uniforms.uNearTreeFade = {near - band, near + band};
    uniforms.uCrownFlight = crownFlight;
    const tree_batch::CrownRange crown{crownFlight,near+band};
    uniforms.uInstanced = 1;
    const vk::GraphicsPipeline* boundPipeline=nullptr;
    const auto use=[&](const auto& pipeline) {
        if(boundPipeline==pipeline.get()) return;
        pipeline->bind(commands,appSceneTarget().extent());
        boundPipeline=pipeline.get();
    };
    const auto drawSet = [&](const auto& batches, const auto& geometry, bool outgoing) {
        tree_batch::ordered(batches,origin+glm::dvec3(eye),alpha,[&](const auto& item) {
            const auto& [key,plant]=item;
            const auto offsetToEye = glm::vec3(plant.origin - origin);
            const auto bounds = plant.bounds.offset(offsetToEye);
            if (!cull::visible(frustum, {bounds.min - 4.f, bounds.max + 4.f})) return;
            const bool groups = tree_batch::needsGroups(phase,eye,bounds.min,bounds.max,far+band,
                gen::kTreeCanopyStart*vegetationScale,gen::kTreeCanopyEnd*vegetationScale);
            if (!groups && phase!=2) return;
            const auto& cell = geometry.at(key);
            const float incoming = cell.fadeStart ? float(std::clamp((now - *cell.fadeStart) / kFadeSeconds, 0.0, 1.0)) : 1.0f;
            const float visibility = outgoing ? 1.0f - incoming : incoming;
            uniforms.uOffset = offsetToEye;
            const int tracks=vegetation::tracks(uniforms,bends,plant.origin,origin);
            const VkBuffer instances = plant.instances->handle();
            constexpr VkDeviceSize offset = 0;
            vkCmdBindVertexBuffers(commands, 1, 1, &instances, &offset);
            const glm::vec3 localEye = eye - uniforms.uOffset;
            const auto localViewer=viewer-uniforms.uOffset;
            const auto treeRoot=[&](std::uint32_t i) {
                if (!plant.treeRoots.empty()) return plant.treeRoots[i];
                gen::Instance instance;
                std::memcpy(&instance,plant.instances->view().data()+i*sizeof(gen::Instance),sizeof(instance));
                return glm::vec4(instance.pos,instance.scale);
            };
            const auto inFrame=[&](const PlantModel& model,glm::vec4 root) {
                const auto p=glm::vec3(root);
                const auto b=model.instanceBounds({.lo=p,.hi=p,.maxScale=root.w}).offset(uniforms.uOffset);
                return cull::visible(frustum,{b.min-2.f,b.max+2.f});
            };
            const glm::vec2 eyeXZ(localEye.x, localEye.z);
            if (phase==2 && plant.scorches && visibility>0.f) {
                uniforms.uFadeMode=7; // Ground burns use the same depth reconstruction as roots.
                uniforms.uFadeRange={1.f,1.f};
                uniforms.uTreeStream=cell.fadeStart ? glm::vec2(incoming,outgoing ? -1.f : 1.f) : glm::vec2(0);
                bindings->bindScene(commands,uniforms);
                begin();
                use(alphaRoots);
                plantModel(gen::Model::BroadleafA,1).mesh->draw(commands,0,6,plant.scorches,plant.firstScorch);
            }
            if (stageRoots && phase == 2 && visibility > 0 && !plant.groups.empty() &&
                gen::hasImpostor(plant.groups.front().model) &&
                glm::distance(eye,glm::clamp(eye,bounds.min,bounds.max)) < std::min(2800.f,gen::kTreeCanopyEnd*vegetationScale)) {
                uniforms.uFacing = this->light.key;
                std::uint32_t count = 0, regular = 0, bare = 0, grandBare = 0;
                const bool winter = treeLook.season==gen::TreeSeason::Winter;
                for (const auto& group : plant.groups) {
                    if (!gen::hasImpostor(group.model)) break;
                    count += group.count;
                    if (group.model < gen::Model::GrandHardwood) regular = count;
                    if (winter && group.model <= gen::Model::BroadleafC) bare = count;
                    if (winter && group.model == gen::Model::GrandHardwood) grandBare += group.count;
                }
                uniforms.uFadeMode = 6;
                uniforms.uHiddenSlotCount = 0;
                uniforms.uTreeStream = cell.fadeStart ? glm::vec2(incoming, outgoing ? -1.f : 1.f) : glm::vec2(0);
                const auto& quad = plantModel(plant.groups.front().model,1).mesh;
                auto roots = [&](std::uint32_t first,std::uint32_t size,float radius,float opacity) {
                    if (!size) return;
                    float width=treeLook.young() ? .55f : treeLook.old() ? 1.09f : 1.f;
                    uniforms.uFadeRange = {radius*width,opacity};
                    bindings->bindScene(commands,uniforms);
                    begin();
                    use(alphaRoots);
                    ++stats.rootDraws;
                    stats.plantLoad.add(pass,PlantLoad::Shade,6,size);
                    quad->draw(commands,0,6,size,first);
                };
                roots(0,bare,3.65f,.26f);
                roots(bare,regular-bare,3.65f,1.f);
                roots(regular,grandBare,7.7f,.26f);
                roots(regular+grandBare,count-regular-grandBare,7.7f,1.f);
            }
            if (!groups) return;
            const auto submit=[&](tree_batch::Draw draw,std::uint32_t start,std::uint32_t count) {
                const auto& mesh=*plantModel(draw.model,draw.lod).mesh;
                const bool tree=gen::hasImpostor(draw.model);
                begin();
                tree_batch::foliageParts(draw,mesh.opaqueCount(),mesh.translucentOffset(),[&](auto part,bool leaves) {
                    if (leaves) use(alpha ? leafAlpha : leafOpaque);
                    else if (tree && draw.lod>0) use(alpha ? atlasAlpha : atlasOpaque);
                    else if (tree) use(alpha ? barkAlpha : barkOpaque);
                    else use(alpha ? alphaPlant : plantPipeline);
                    if (tree) ++stats.treeDraws;
                    stats.plantLoad.add(pass,PlantLoad::layer(draw.model,draw.lod),part.indices,count);
                    mesh.draw(commands,part.first,part.indices,count,start);
                });
            };
            if (!plant.groups.empty() && gen::hasImpostor(plant.groups.front().model))
                tree_batch::atlasTable(uniforms.uAtlasFrames,atlasFrames,plant.atlasEnds);
            tree_batch::Batch batch;
            std::optional<tree_batch::Draw> bound;
            const auto emit = [&](tree_batch::Draw draw, std::uint32_t start, std::uint32_t count) {
                const bool autumn=treeLook.season==gen::TreeSeason::Autumn &&
                    (draw.model<=gen::Model::BroadleafC || draw.model==gen::Model::GrandHardwood);
                if (!bound || !bound->sameUniforms(draw) || bool(uniforms.uAutumnCrown)!=autumn) {
                    uniforms.uTrackCount=0;
                    uniforms.uAutumnCrown=autumn;
                    uniforms.uMidTree = draw.lod == 1;
                    uniforms.uFadeMode = draw.mode;
                    uniforms.uFadeRange = draw.mode ? glm::vec2(draw.edge-band,draw.edge+band) : glm::vec2(0);
                    uniforms.uTreeViewer={viewer-eye,0.f};
                    if (draw.lod<0) {
                        const auto fade=tree_batch::overlay(draw.lod);
                        uniforms.uFadeRange={fade.full,fade.end};
                        uniforms.uTreeViewer.w=plantModel(draw.model,0).bounds.max.y;
                    }
                    uniforms.uAtlasBatch=draw.lod>0;
                    bindings->bindScene(commands,uniforms);
                    uniforms.uAtlasBatch=false;
                    bound = draw;
                }
                submit(draw,start,count);
            };
            if (stageLod<0 && visibility>0.f && !street.active() && treeLook.season!=gen::TreeSeason::Autumn &&
                !plant.groups.empty() && gen::hasImpostor(plant.groups.back().model) &&
                tree_batch::wholeSide(frustum,bounds,eye,viewer,phase,far+band,vegetationScale)) {
                uniforms.uTransitionSide=-1;
                uniforms.uCellOpacity=1.f;
                uniforms.uTreeStream=cell.fadeStart ? glm::vec2(incoming,outgoing ? -1.f : 1.f) : glm::vec2(0);
                uniforms.uPlantVisibility=glm::vec2(0);
                uniforms.uParkedCar=false;
                uniforms.uHiddenSlotCount=0;
                const auto n=plant.atlasEnds.back();
                emit({plant.groups.front().model,2,0,0,0,6},0,n);
                if (!alpha) { stats.plants[0]+=n; stats.triangles[0]+=2*n; }
                return;
            }
            // Shrubs and grass share per-cell bindings. Keep the individual culling
            // and transition tests, then join only consecutive equal draws.
            tree_batch::Batch foliage;
            int foliageMode=-1;
            glm::vec2 lastVisibility(-1.f);
            const auto emitFoliage=[&](tree_batch::Draw draw,std::uint32_t start,std::uint32_t count) {
                const auto range=gen::plantVisibility(draw.model);
                const int active=gen::flexible(draw.model) ? tracks : 0;
                if (foliageMode!=draw.mode || range!=lastVisibility || uniforms.uTrackCount!=active) {
                    uniforms.uTrackCount=active;
                    lastVisibility=range;
                    uniforms.uPlantVisibility=range;
                    uniforms.uAutumnCrown=false;
                    uniforms.uMidTree=false;
                    uniforms.uFadeMode=draw.mode;
                    uniforms.uFadeRange=draw.mode ? glm::vec2(draw.edge-16.f,draw.edge+16.f) : glm::vec2(0);
                    bindings->bindScene(commands,uniforms);
                    foliageMode=draw.mode;
                }
                submit(draw,start,count);
            };
            for (const auto& group : plant.groups) {
                const bool tree = gen::hasImpostor(group.model);
                const bool shrub = gen::shrub(group.model);
                const bool blades = gen::plantedGrass(group.model);
                const bool herbs=gen::groundDetail(group.model);
                if (!shrub && !blades && !herbs && foliage.count) foliage.flush(emitFoliage);
                if (herbs && glm::distance(localEye,glm::clamp(localEye,group.lo,group.hi))>
                             gen::plantVisibility(group.model).y) continue;
                if (!tree) batch.flush(emit);
                if (!tree && phase > 1) break;
                // The grass cards and field stalks have sunk completely below
                // the snow by this point. Keep the standing reeds at the shore.
                if (light.weather.x >= .86f && gen::isGrass(group.model) && group.model != gen::Model::Reeds)
                    continue;
                if (visibility <= 0.0f) continue;
                if (blades && alpha && visibility == 1.f && uniforms.uFarTileLevel < 0 && uniforms.uFarOpacity == 1.f)
                    continue;
                uniforms.uCellOpacity = tree ? 1.0f : visibility;
                uniforms.uTransitionSide = tree ? -1 : int(outgoing);
                uniforms.uTreeStream = tree && cell.fadeStart
                    ? glm::vec2(incoming, outgoing ? -1.0f : 1.0f) : glm::vec2(0.0f);
                const auto bounds = cull::Aabb{group.lo - glm::vec3(40), group.hi + glm::vec3(40)};
                if (!cull::visible(frustum, bounds.offset(uniforms.uOffset))) continue;
                const glm::vec2 lo(group.lo.x, group.lo.z), hi(group.hi.x, group.hi.z);
                const float distance = glm::length(eyeXZ - glm::clamp(eyeXZ, lo, hi));
                const bool crop = group.model == gen::Model::CropStalks || group.model == gen::Model::CropHead;
                const auto bladesAt = blades ? gen::grassIndices(glm::distance(localEye,
                    glm::clamp(localEye,group.lo,group.hi))) : gen::GrassIndices{};
                if ((blades && !bladesAt.count)
                    || (!blades && gen::isGrass(group.model) && distance > (crop ? 250.0f : gen::kGrassFar))
                    || (shrub && distance > 450.0f)
                    || (tree && glm::distance(localEye, glm::clamp(localEye, group.lo, group.hi)) >= gen::kTreeCanopyEnd * vegetationScale))
                    continue;
                uniforms.uPlantVisibility = shrub ? glm::vec2(320.0f, 450.0f) : glm::vec2(0.0f);
                if (gen::isGrass(group.model) && !crop)
                    uniforms.uPlantVisibility = glm::vec2(32.f,gen::kGrassFar);
                parkedSlots(uniforms,group,plant.origin,origin,hiddenCars);
                glm::vec2 bendMargin(0.0f);
                if (tracks && gen::flexible(group.model)) bendMargin={1.6f,1.6f};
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
                    const bool atlas = tree && lod > 0;
                    if (alpha && !tree && phase != (mode ? int(mode == 2) : int(outgoing))) return;
                    const int firstPhase = mode == 2 ? 1 : 0;
                    if (alpha && tree && ((mode == 0 && !atlas) || phase < firstPhase ||
                        phase > firstPhase + int(atlas) + int(mode == 5))) return;
                    const auto& model = plantModel(group.model, lod);
                    const auto& mesh = *model.mesh;
                    if (!mesh.count()) return;
                    const auto modelBounds = model.instanceBounds(group, bendMargin);
                    const auto worldBounds=modelBounds.offset(uniforms.uOffset);
                    if (!cull::visible(frustum,worldBounds)) return;
                    if (street.active()) {
                        const float pad=tree ? 2.f : shrub || blades ? .55f : .08f;
                        if (street.hidden({worldBounds.min-pad,worldBounds.max+pad})) {
                            if(!alpha) ++stats.streetProps;
                            return;
                        }
                    }
                    if (alpha && tree) {
                        const float run = std::max(0.0f, distance - 1.42f * (group.lo.x - modelBounds.min.x));
                        const float rise = std::max(0.0f, localEye.y - modelBounds.min.y);
                        if (atlas && 3.0f * rise * rise <= run * run) {
                            if (phase > firstPhase + int(mode == 5)) return;
                            if (mode == 0 && glm::length(glm::max(glm::abs(localEye - modelBounds.min),
                                glm::abs(localEye - modelBounds.max))) < gen::kTreeCanopyStart * vegetationScale) return;
                        }
                    }
                    auto first = alpha && mode == 0 && uniforms.uCellOpacity >= .999f ? mesh.translucentOffset() : 0u;
                    auto count = mesh.count() - first;
                    if (atlas) {
                        const auto side = mesh.count()-6u;
                        if (alpha) {
                            if (mode != 5 || phase != 1) {
                                first = phase == firstPhase ? 0u : side;
                                count = first ? 6u : side;
                            }
                        } else {
                            const auto run = distance;
                            const auto rise = std::max(0.f, localEye.y - modelBounds.min.y);
                            if (3.f * rise * rise < run * run) count = side;
                        }
                    }
                    if (first == mesh.count()) return;
                    if (tree) {
                        if (lod==0 && stageLod<0) {
                            const tree_batch::Band fade{near-band,near+band};
                            for (auto i=group.first;i<group.first+group.count;++i) {
                                const auto root=treeRoot(i);
                                if (mode && !fade.visible(crown.project(localViewer-glm::vec3(root)),phase)) continue;
                                if (!inFrame(model,root)) continue;
                                batch.append({group.model,lod,mode,mode ? edge : 0.f,first,count},i,1,emit);
                                if (!alpha) { ++stats.plants[0]; stats.triangles[0]+=count/3; }
                            }
                            return;
                        }
                        const auto batchModel=atlas && treeLook.season!=gen::TreeSeason::Autumn
                            ? plant.groups.front().model : group.model;
                        batch.append({batchModel,lod,mode,mode ? edge : 0.f,first,count},group.first,group.count,emit);
                    } else if (shrub || blades || herbs) {
                        if (blades && !lod) {
                            first=bladesAt.first;
                            count=bladesAt.count;
                        }
                        foliage.append({group.model,lod,mode,edge,first,count},group.first,group.count,emitFoliage);
                    } else {
                        uniforms.uTrackCount=gen::flexible(group.model) ? tracks : 0;
                        foliageMode=-1; // Another material changes the bound instance fade.
                        uniforms.uAutumnCrown = false;
                        uniforms.uMidTree = false;
                        uniforms.uFadeMode = mode;
                        uniforms.uFadeRange = mode ? glm::vec2(edge-16.f,edge+16.f) : glm::vec2(0);
                        bindings->bindScene(commands, uniforms);
                        begin();
                        use(alpha ? alphaPlant : plantPipeline);
                        stats.plantLoad.add(pass,PlantLoad::layer(group.model,lod),count,group.count);
                        mesh.draw(commands, first, count, group.count, group.first);
                    }
                    if (!alpha) {
                        stats.plants[0] += group.count;
                        stats.triangles[0] += static_cast<long long>(count / 3) * group.count;
                    }
                };
                if (!tree) {
                    const float range = glm::distance(localEye,glm::clamp(localEye,group.lo,group.hi));
                    const bool snag=group.model==gen::Model::BurntSnag;
                    const bool prop = gen::smallProp(group.model);
                    if ((prop && range>(snag ? 1250.f : 340.f)) || (shrub && range>450.f)) continue;
                    if (gen::isBike(group.model) && range<gen::kBikeDetailRange) {
                        draw(gen::kBikeDetailLod,0,0.f);
                        continue;
                    }
                    if (prop) uniforms.uPlantVisibility = snag ? glm::vec2(850,1250) : glm::vec2(255,340);
                    if (!prop && !shrub) {
                        draw(plant.lod, 0, 0.f);
                        continue;
                    }

                    const float end = glm::length(glm::max(glm::abs(localEye-group.lo),glm::abs(localEye-group.hi)));
                    const float edge = shrub ? 90.f : 72.f;
                    if (range < edge + 16.f) draw(0, end > edge - 16.f ? 1 : 0, edge);
                    if (end > edge - 16.f) draw(1, range < edge + 16.f ? 2 : 0, edge);
                    continue;
                }
                if (stageLod >= 0) {
                    draw(stageLod, 0, 0.f);
                    continue;
                }
                const auto closest = localViewer-glm::clamp(localViewer,group.lo,group.hi);
                const auto extent = glm::max(glm::abs(localViewer-group.lo),glm::abs(localViewer-group.hi));
                const float treeDistance = glm::length(crown.project(closest));
                const float treeEnd = glm::length(crown.project(extent));
                const bool detailed = treeDistance < near + band;
                const bool medium = treeEnd > near - band && treeDistance < far + band;
                const bool coarse = treeEnd > far - band;
                if (detailed) draw(0, medium ? 1 : 0, near);
                if (treeDistance<tree_batch::kClose.end && !(debugOff & kNoTreeClose) && phase<=0) {
                    const float height=plantModel(group.model,0).bounds.max.y;
                    for (int lod:{tree_batch::kCloseMesh,tree_batch::kInsideMesh}) {
                        const auto fade=tree_batch::overlay(lod);
                        if (treeDistance>=fade.end) continue;
                        const auto& model=plantModel(group.model,lod);
                        if (!model.mesh || !cull::visible(frustum,model.instanceBounds(group).offset(uniforms.uOffset))) continue;
                        for (auto i=group.first;i<group.first+group.count;++i) {
                            const auto root=treeRoot(i);
                            const auto delta=tree_batch::toCrown(localViewer-glm::vec3(root),height*root.w);
                            if (!fade.visible(delta,phase) || !inFrame(model,root)) continue;
                            const auto n=model.mesh->count();
                            batch.append({group.model,lod,1,fade.end,0,n},i,1,emit);
                            if (!alpha) stats.triangles[0]+=n/3;
                        }
                    }
                }
                if (medium) draw(1, detailed && coarse ? 5 : detailed ? 2 : coarse ? 1 : 0, coarse ? far : near);
                if (coarse) draw(2, medium ? 2 : 0, far);
            }
            batch.flush(emit);
            foliage.flush(emitFoliage);
        });
    };
    if (stageQuery && !alpha) vkCmdBeginQuery(commands, stageQuery, 0, stagePipeline ? 0 : VK_QUERY_CONTROL_PRECISE_BIT);
    drawSet(plants, cells, false);
    drawSet(leavingPlants, leaving, true);
    if (stageQuery && !alpha) vkCmdEndQuery(commands, stageQuery, 0);
}
