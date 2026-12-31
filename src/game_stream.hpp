#pragma once

#include "renderer.hpp"
#include "world.hpp"

#include <SDL3/SDL.h>
#include <algorithm>

inline void queueWorldChanges(Renderer& renderer, World::Changes& changes, bool warming) {
    std::sort(changes.farUploads.begin(), changes.farUploads.end(),
              [](const FarMesh& a, const FarMesh& b) { return a.tile.level > b.tile.level; });
    std::sort(changes.farEvictions.begin(), changes.farEvictions.end(),
              [](const world::FarTile& a, const world::FarTile& b) { return a.level > b.level; });
    for (const FarMesh& m : changes.farUploads) renderer.uploadFar(m.tile, m.mesh, m.changed || bool(m.ruins));
    for (const world::FarTile& t : changes.farEvictions) renderer.evictFar(t.key());
    for (const grid::CellCoord c : changes.evictions) renderer.evictCell(c);
    for (CellMesh& m : changes.uploads)
        renderer.uploadCell(m.cell, m.lod, std::move(m.mesh), std::move(m.plants), m.replacesFar, !warming, m.replaySwap);
}

inline void streamWorld(World& world, Renderer& renderer, const Camera& camera, bool warming,float dt=0.f) {
    const std::size_t budget = (warming ? 16u : 4u) << 20;
    const glm::dvec3 eye = camera.precisePosition();
    const glm::dvec2 at(eye.x, eye.z);
    const double aboveGround = eye.y - std::max(0.0, world.island().ground(at));
    World::Changes changes = world.update(at, budget, warming, aboveGround,
        [&renderer](grid::CellCoord cell) { return renderer.cellCoverageComplete(cell); }, renderer.drawDistanceScale());
    queueWorldChanges(renderer,changes,warming);
    renderer.stream(budget, double(SDL_GetTicks()) / 1000.0, at, float(aboveGround));
    renderer.previewTerrain(world,camera,dt);
}
