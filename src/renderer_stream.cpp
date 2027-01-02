#include "renderer_backend.hpp"
#include "distant_draw.hpp"

#include "app_window.hpp"
#include "tree_batch.hpp"
#include "gen/tree.hpp"
#include "gen/car.hpp"
#include "vulkan_context.hpp"

cull::Aabb Renderer::Backend::PlantModel::instanceBounds(const gen::InstanceGroup& group, glm::vec2 bend) const {
    const auto extent = glm::max(glm::abs(bounds.min), glm::abs(bounds.max));
    const auto radius = glm::length(glm::vec2(extent.x, extent.z)) * group.maxScale + .05f;
    const auto low = std::min(0.0f, bounds.min.y * group.maxScale);
    const auto high = std::max(0.0f, bounds.max.y * group.maxScale);
    return {group.lo + glm::vec3(-radius - bend.x, low - bend.y, -radius - bend.x),
            group.hi + glm::vec3(radius + bend.x, high, radius + bend.x)};
}

void Renderer::streetCullForCapture(bool enabled) {
    if (enabled) backend_->debugOff&=~kNoStreetCull;
    else backend_->debugOff|=kNoStreetCull;
    backend_->shadowSamples={};
}

void Renderer::Backend::prepareStreet(const glm::mat4& vp,glm::vec3 eye,glm::dvec3 origin) {
    stats.streetTriangles=stats.streetDraws=stats.occludedTriangles=stats.streetProps=0;
    street.begin(vp,eye,!(debugOff&Renderer::kNoStreetCull));
    if (debugOff&Renderer::kNoStreetCull) return;
    const auto nearCells=[&](auto visit) {
        for (const auto& entry:cells) {
            const auto& cell=entry.second;
            if (cell.fadeStart || cell.retiring || cell.buildings.empty()) continue;
            const auto at=glm::vec3(cell.origin-origin);
            const auto d=glm::vec2(at.x-eye.x,at.z-eye.z)+float(grid::kCellSize)*.5f;
            if (glm::dot(d,d)>460.f*460.f) continue;
            for (const auto& b:cell.buildings)
                if (b.shell.valid() && (!interiorPlan || interiorPlan->seed!=b.seed)) visit(b,at);
        }
    };
    nearCells([&](const auto& b,auto at){street.survey(b.shell,at);});
    if (!street.startMask()) return;
    nearCells([&](const auto& b,auto at){
        for (const auto& f:facades) if (f.radius<0) {
            const auto d=glm::vec3(f.centre-origin)-at;
            if (d.x>=b.bounds.min.x+f.radius && d.x<=b.bounds.max.x-f.radius &&
                d.z>=b.bounds.min.z+f.radius && d.z<=b.bounds.max.z-f.radius) return;
        }
        street.add(b.shell,at);
    });
}

void Renderer::Backend::drawCell(VkCommandBuffer commands,const MeshDraw& item,const cull::Frustum& frustum,
                                 glm::vec3 offset,glm::vec3 eye,std::uint32_t first,std::uint32_t end,bool opaque) {
    if (item.crowns && first<item.mesh->translucentOffset() &&
        ((debugOff&(kNoDistantForest|kNoForestView)) || !gen::treeline::inRange(item.bounds,eye-offset,vegetationScale))) {
        const auto count=gen::treeline::withoutCrowns(first,end,item.mesh->translucentOffset(),item.crowns,
            [&](auto at,auto size){item.mesh->draw(commands,at,size);});
        if (opaque) {
            stats.meshes[0]+=count!=0;
            stats.triangles[0]+=count/3;
        }
        return;
    }
    if (!opaque || (debugOff&kNoStreetCull) || item.buildings.empty()) {
        item.mesh->draw(commands,first,end-first);
        if (opaque) {
            ++stats.meshes[0];
            stats.triangles[0]+=(end-first)/3;
        }
        return;
    }
    const auto count=street.draw(frustum,offset,item.buildings,first,end,[&](auto start,auto size) {
        item.mesh->draw(commands,start,size);
        ++stats.streetDraws;
    },&stats.occludedTriangles);
    stats.meshes[0]+=count!=0;
    stats.triangles[0]+=count/3;
    stats.streetTriangles+=(end-first-count)/3;
}

void Renderer::Backend::drawShadowCell(VkCommandBuffer command,const MeshDraw& item,const cull::ShadowVolume& light,
                                       glm::vec3 offset,std::uint32_t first,std::uint32_t end,int level,float texel) {
    const auto draw=[&](auto start,auto size){item.mesh->draw(command,start,size);};
    const auto count=item.crowns
        ? gen::treeline::withoutCrowns(first,end,item.mesh->translucentOffset(),item.crowns,draw)
        : street.drawShadow(light,offset,texel,item.buildings,first,end,draw);
    stats.meshes[1+level]+=count!=0;
    stats.triangles[1+level]+=count/3;
    stats.shadowSkipped[level]+=(end-first-count)/3;
}

void Renderer::setTreeViewer(glm::dvec3 at) { backend_->treeViewer = at; }

void Renderer::updateTreeDetail(float cpuMs, float seconds) {
    if (!std::isfinite(seconds) || seconds <= 0.0f) return;
    auto& b = *backend_;
    float gpuMs = 0.0f;
    for (float pass : b.stats.gpuMs) gpuMs += pass;
    gpuMs=b.timing.budget(gpuMs);
    b.trees.sample(std::min(cpuMs + gpuMs, 250.0f), std::min(seconds, .25f));

    tuneSceneResolution(seconds, gpuMs > 0 ? cpuMs + gpuMs : 0.f);
    b.drawDistance.sample(seconds);

    const float step = std::min(seconds, .1f) * .085f;
    b.distanceScale += std::clamp(b.drawDistance.scale() - b.distanceScale, -step, step);
    b.vegetationScale += std::clamp(b.distanceScale - b.vegetationScale, -step, step);
}

namespace {
MeshDraw upload(const pack::Mesh& mesh, glm::dvec3 origin, int lod) {
    return {origin, cull::bounds(mesh.vertices), vk::PackedMesh::create(appGraphicsContext(), mesh), lod};
}
}

void Renderer::uploadCell(grid::CellCoord cell, int lod, pack::Mesh mesh, gen::Instances plants, bool replacesFar,
                          bool arrivingVisible, bool replaySwap) {
    auto& queue = backend_->pending;
    std::erase_if(queue, [&](const auto& pending) { return pending.cell == cell; });
    Backend::PendingCell next{cell, lod, std::move(mesh), std::move(plants), {}, 0, replacesFar, arrivingVisible, replaySwap};
    if (replaySwap) {
        const auto first = std::find_if(queue.begin(), queue.end(), [](const auto& item) { return !item.replaySwap; });
        queue.insert(first, std::move(next));
    } else queue.push_back(std::move(next));
}

void Renderer::evictCell(grid::CellCoord cell) {
    auto& b = *backend_;
    const auto key = grid::key(cell);
    std::erase_if(b.pending, [&](const auto& pending) { return pending.cell == cell; });
    const auto current = b.cells.find(key);
    if (current == b.cells.end()) return;
    current->second.fadeStart = b.now;
    current->second.retiring = true;
    b.leaving.insert_or_assign(key, std::move(current->second));
    b.cells.erase(current);
    b.leavingPlants.erase(key);
    if (auto old = b.plants.extract(key)) b.leavingPlants.insert(std::move(old));
    b.coverageDirty = true;
}

bool Renderer::cellCoverageComplete(grid::CellCoord cell) const {
    const auto it = backend_->cells.find(grid::key(cell));
    return it != backend_->cells.end() && !(it->second.replacesFar && it->second.fadeStart);
}

void Renderer::uploadFar(const world::FarTile& tile, const pack::Mesh& mesh, bool changed) {
    if (mesh.empty()) return;
    auto& b = *backend_;
    if (const auto it = b.far.find(tile.key()); it != b.far.end()) {
        auto& current = it->second;
        if (changed || (current.retiring && !current.crowns && gen::treeline::crownCount(mesh))) {
            // Keep the existing coverage and transition state. Swapping the
            // silhouette must not expose the coarser tile underneath.
            current.mesh=vk::PackedMesh::create(appGraphicsContext(),mesh);
            current.bounds=cull::bounds(mesh.vertices);
            current.crowns=gen::treeline::crownCount(mesh);
            b.farBytes+=mesh.bytes();
        }
        if (current.retiring) {
            current.fadeStart = 2.0 * b.now - Backend::kFarFadeSeconds - *current.fadeStart;
            current.retiring = false;
            b.farCoverageDirty = true;
        }
        return;
    }
    const auto pos = tile.origin();
    auto visual = upload(mesh, {pos.x, 0.0, pos.y}, tile.level);
    visual.crowns=gen::treeline::crownCount(mesh);
    visual.fadeStart = b.now;
    b.far.emplace(tile.key(), std::move(visual));
    b.farBytes += mesh.bytes();
    b.farCoverageDirty = true;
}
void Renderer::previewTerrain(const World& world,const Camera& camera,float dt) {
    auto& b=*backend_;
    const auto eye=camera.precisePosition();
    const auto previous=std::exchange(b.lastEye,eye);
    const glm::dvec2 forward(std::sin(camera.yaw),-std::cos(camera.yaw));
    b.showPreview=(previous && world::rapidFlight(eye-*previous,dt)) || world.loadingAhead(forward);
    if (!b.showPreview) for (const auto& pending:b.pending)
        if (!b.cells.contains(grid::key(pending.cell)) && world::distantAhead(
            grid::cellOrigin(pending.cell)+.5*grid::kCellSize-glm::dvec2(eye.x,eye.z),forward)) { b.showPreview=true; break; }
    if (!b.showPreview) return;
    const auto patch=world::FlightPreview::around({eye.x,eye.z},camera.far());
    if (b.previewMesh && patch==b.preview) return;
    b.preview=patch;
    b.previewMesh=vk::PackedMesh::create(appGraphicsContext(),patch.mesh(world.island(),world.plan().bounds()));
}
void Renderer::evictFar(std::uint64_t key) {
    auto& b = *backend_;
    const auto it = b.far.find(key);
    if (it == b.far.end() || it->second.retiring) return;
    auto& visual = it->second;
    const double age = visual.fadeStart ? std::clamp(b.now - *visual.fadeStart, 0.0, Backend::kFarFadeSeconds)
                                        : Backend::kFarFadeSeconds;
    visual.fadeStart = b.now + age - Backend::kFarFadeSeconds;
    visual.retiring = true;
    b.farCoverageDirty = true;
}

void Renderer::stream(std::size_t budget, double now, glm::dvec2, float aboveGround) {
    auto& b = *backend_;
    b.treeAltitude = aboveGround;
    b.now = now;
    std::erase_if(b.leaving, [&](const auto& item) {
        if (now - *item.second.fadeStart < Backend::kFadeSeconds) return false;
        b.leavingPlants.erase(item.first);
        return true;
    });
    for (auto& [key, cell] : b.cells) {
        if (!cell.fadeStart || b.leaving.contains(key)) continue;
        if (now - *cell.fadeStart >= Backend::kFadeSeconds) cell.fadeStart.reset();
    }
    b.stats.streamedBytes = std::exchange(b.farBytes, 0);
    std::size_t uploaded = 0, deferred = 0;
    while (uploaded < budget && deferred < b.pending.size()) {
        auto& item = b.pending.front();
        const auto key = grid::key(item.cell);
        const auto previous = b.cells.find(key);
        if (!item.replaySwap && previous != b.cells.end() && previous->second.fadeStart) {
            b.pending.push_back(std::move(item));
            b.pending.pop_front();
            ++deferred;
            continue;
        }
        if (!item.gpu) item.gpu = vk::PackedMesh::allocate(appGraphicsContext(), item.mesh);
        const auto remaining = item.mesh.empty() ? 0 : item.mesh.bytes() - item.uploaded;
        const auto uploadBytes = std::min(remaining, budget - uploaded);
        if (uploadBytes) item.gpu->uploadRange(item.mesh, item.uploaded, item.uploaded + uploadBytes);
        item.uploaded += uploadBytes;
        uploaded += uploadBytes;
        if (remaining > uploadBytes) break;
        deferred = 0;
        const auto pos = grid::cellOrigin(item.cell);
        MeshDraw ready{{pos.x, 0, pos.y}, cull::bounds(item.mesh.vertices), std::move(item.gpu), item.lod};
        ready.buildings=std::move(item.mesh.buildings);
        ready.lamps=std::move(item.mesh.lamps);
        ready.counters=std::move(item.mesh.counters);
        // Use the final instance list so removed or damaged lights cannot
        // leave a pool of light behind. Match the bent arm of the lantern.
        for (const auto& group:item.plants.groups) if (group.model==gen::Model::Lantern)
            for (auto k=group.first;k<group.first+group.count;++k) {
                const auto& pole=item.plants.data[k];
                const glm::vec3 d(1.32f*std::sin(pole.yaw),5.25f,1.32f*std::cos(pole.yaw));
                ready.lamps.emplace_back(pole.pos+d*pole.scale,1.58f*pole.scale);
            }
        if (item.mesh.groundIndices && item.lod>=0 && item.lod<=2) {
            const auto id=item.mesh.vertices[item.mesh.indices.front()].windowId;
            ready.mountain=(id>>28)==6u && std::none_of(item.mesh.vertices.begin(),item.mesh.vertices.end(),
                [](const auto& v){ return (v.normalMaterial>>24)==0u && (v.windowId>>28)!=6u; });
        }
        if (item.replaySwap) {
            // A seek or fresh breach must never crossfade damage states.
            // Replace both geometry and vegetation on the same upload.
            b.leaving.erase(key);
            b.leavingPlants.erase(key);
            b.shadowSamples = {};
        } else if (previous != b.cells.end()) {
            ready.fadeStart = now;
            previous->second.fadeStart = now;
            b.leaving.insert_or_assign(key, std::move(previous->second));
            b.leavingPlants.erase(key);
            if (auto old = b.plants.extract(key)) b.leavingPlants.insert(std::move(old));
        } else if (const auto retired = b.leaving.find(key); retired != b.leaving.end()) {
            const double age = std::clamp(now - *retired->second.fadeStart, 0.0, Backend::kFadeSeconds);
            if (retired->second.lod == ready.lod) {
                ready.replacesFar = true;
                ready.fadeStart = now + age - Backend::kFadeSeconds;
                b.leaving.erase(retired);
                b.leavingPlants.erase(key);
            } else {
                ready.fadeStart = retired->second.fadeStart;
                retired->second.retiring = false;
            }
        } else if (item.arrivingVisible) {
            ready.replacesFar = item.replacesFar;
            ready.fadeStart = now;
        }
        b.cells.insert_or_assign(key, std::move(ready));
        b.coverageDirty = true;
        const int lod = std::clamp(item.lod, 0, gen::kPlantLods - 1);
        if (!item.plants.empty()) {
            auto instances = vk::UploadBuffer::create(appGraphicsContext(), item.plants.bytes(),
                                                       VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
            instances->write(std::as_bytes(std::span(item.plants.data)));
            cull::Aabb plantBounds;
            float radius = 0.f;
            bool snags = false;
            std::vector<glm::vec4> roots;
            const bool closeEnabled = !(b.debugOff & kNoTreeClose);
            for (const auto& group : item.plants.groups) {
                const bool tree = gen::hasImpostor(group.model);
                if (tree) radius = std::max(radius, tree_batch::rootRadius(group.model,b.treeLook)*group.maxScale);
                if (group.model==gen::Model::BurntSnag) snags=true;
                if (tree && closeEnabled && lod==0)
                    for (auto i=group.first;i<group.first+group.count;++i) roots.emplace_back(item.plants.data[i].pos,item.plants.data[i].scale);
                const bool small = gen::smallProp(group.model) || gen::shrub(group.model);
                const int levels = tree ? gen::kPlantLods : small ? 2 : lod+1;
                const int first = gen::isBike(group.model) ? gen::kBikeDetailLod : tree || small ? 0 : lod;
                for (int detail = first; detail < levels; ++detail) {
                    const auto& model = b.plantModel(group.model,detail);
                    if (!model.mesh) b.loadPlant(group.model,detail);
                    if (!model.mesh->count()) continue;
                    const auto bounds = model.instanceBounds(group);
                    plantBounds.min = glm::min(plantBounds.min, bounds.min);
                    plantBounds.max = glm::max(plantBounds.max, bounds.max);
                }
            }
            const auto firstScorch=std::uint32_t(item.plants.data.size())-item.plants.scorches;
            if (item.plants.scorches && !b.plantModel(gen::Model::BroadleafA,1).mesh)
                b.loadPlant(gen::Model::BroadleafA,1); // shared projector quad
            for (auto i=firstScorch;i<item.plants.data.size();++i) {
                const auto& mark=item.plants.data[i];
                plantBounds.min=glm::min(plantBounds.min,mark.pos-mark.scale);
                plantBounds.max=glm::max(plantBounds.max,mark.pos+mark.scale);
            }
            b.plants.insert_or_assign(key, Backend::PlantDraw{{pos.x, 0.0, pos.y}, plantBounds,
                item.plants.groups, std::move(roots), std::move(instances), lod, firstScorch, item.plants.scorches,
                tree_batch::atlasEnds(item.plants.groups), radius, snags});
        } else {
            b.plants.erase(key);
        }
        uploaded += item.plants.bytes();
        b.pending.pop_front();
    }
    b.stats.streamedBytes += uploaded;
}

void Renderer::Backend::loadPlant(gen::Model model, int detail) {
    std::vector<Vertex> close,inside;
    const bool layered=gen::hasImpostor(model) && detail==0 && !(debugOff & kNoTreeClose);
    const auto mesh=pack::indexedCell(layered ? gen::treeMesh(model,treeLook,{&close,&inside}) :
                                              gen::plantMesh(model,detail,treeLook));
    const auto add=[&](int lod,const std::vector<Vertex>& layer) {
        if (layer.empty()) return;
        const auto geometry=pack::indexedCell(layer);
        plantModel(model,lod)={vk::PackedMesh::create(appGraphicsContext(),geometry),cull::bounds(geometry.vertices)};
    };
    add(tree_batch::kCloseMesh,close);
    add(tree_batch::kInsideMesh,inside);
    if (detail==2 && gen::hasImpostor(model)) atlasFrames[int(model)]=tree_batch::atlasFrame(mesh);
    plantModel(model,detail) = {
        vk::PackedMesh::create(appGraphicsContext(), mesh), cull::bounds(mesh.vertices)};
}

// Change the simulation frame on this device. Materials, sky pipelines,
// vegetation models and character rigs belong to the same seed. Never
// let an old cell or a shadow at a coincident local coordinate survive.
void Renderer::switchLandscape(const town::Plan& plan) {
    auto& b=*backend_;
    vk::require(vkDeviceWaitIdle(appGraphicsContext().device()), "finish previous landscape");
    b.pending.clear();
    b.cells.clear();
    b.leaving.clear();
    b.plants.clear();
    b.leavingPlants.clear();
    b.far.clear();
    b.previewMesh.reset(); b.lastEye.reset(); b.showPreview=false;
    b.farBytes=0;
    b.farCoverageDirty=b.coverageDirty=true;
    b.farCoveragePending=b.coveragePending=b.nearFading=false;
    b.shadowSamples={};
    b.cachedCascades={};
    b.vehicleCasters={};
    b.actors.clear();
    b.fences.clear();
    b.fenceHoles.clear();
    b.characters.clear();
    b.headlights.clear();
    b.wake.clear();
    b.bends={};
    b.hiddenCars.clear();
    b.treeViewer.reset();
    b.particles.clear();
    b.markers.clear();
    b.facades.clear();
    b.particleCount=b.markerVertices=0;
    b.interior.reset();
    b.interiorMesh.reset();
    b.interiorPlan.reset();
    b.lobbyVisibility=0.f;
    b.reception={};
    b.stats={};
    setLandscape(plan);
}

void Renderer::setSeason(gen::TreeSeason season) {
    auto& b = *backend_;
    if (b.treeLook.season == season) return;
    vk::require(vkDeviceWaitIdle(appGraphicsContext().device()), "wait for foliage draws");
    b.treeLook.season = season;
    b.bakeTrees(appShaderLoader(b.shaderDir));
    b.shadowSamples = {};
    // Keep roots, batches and streamed cells. Detail zero rebuilds both additive layers.
    for (int i=0;i<gen::kFirstBush;++i)
        for (int lod=0;lod<gen::kPlantLods;++lod)
            if (b.plantModel(gen::Model(i),lod).mesh) b.loadPlant(gen::Model(i),lod);
}
