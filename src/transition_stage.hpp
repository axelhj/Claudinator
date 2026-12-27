#pragma once
#include "hill_stage.hpp"
#include "gen/field_mesh.hpp"
#include "gen/far_terrain.hpp"
#include "study_capture.hpp"

namespace transition_lab {

inline bool run(SDL_Window* window, const std::string& path, const char* shaders, std::uint64_t seed) {
    StudyCapture lab;
    if (!lab.init(window, path, shaders)) return false;
    const town::Plan plan(seed);
    const auto& land = plan.island();
    const auto site = hill_lab::hillside(land);
    if (!site.height) return false;
    const auto mountain = hill_lab::camera(site, 1280., 280., 490., 47.);
    const auto wall = hill_lab::camera(site, 262., 48., 136., 49.);
    const auto sample = [&](const Camera& c, const std::string& name, double duration) {
        const double start = lab.now;
        for (int i = 0; i <= 8; ++i)
            if (!lab.capture(c, name + "-" + std::to_string(i), start + duration * i / 8.)) return false;
        return true;
    };
    const auto far = [&](int level, glm::dvec2 p) {
        const double size = world::kFarTile[level];
        const int radius = level ? 0 : 1;
        for (int z = -radius; z <= radius; ++z) for (int x = -radius; x <= radius; ++x) {
            world::FarTile tile{level, int(std::floor(p.x / size)) + x, int(std::floor(p.y / size)) + z};
            auto mesh = world::farTerrain(plan, tile);
            std::erase_if(mesh, [](const auto& v) { return v.material != std::uint32_t(Material::Ground); });
            lab.renderer.uploadFar(tile, pack::indexedCell(mesh));
        }
    };
    const auto cells = [&](glm::dvec2 p, int lod, bool farm, bool arriving, bool stalks = false) {
        lab.now += .01;
        const auto at = grid::cellAt(p.x, p.y);
        for (int z = -2; z <= 2; ++z) for (int x = -2; x <= 2; ++x) {
            const grid::CellCoord cell{at.x+x,at.z+z};
            std::vector<Vertex> ground;
            gen::TerrainSurface surface(ground, gen::terrainQuads(lod), grid::kCellSize);
            gen::addTerrain(ground, land, cell, lod, nullptr, &surface);
            if (farm) {
                gen::markFieldBackdrop(ground, plan, cell);
                gen::addFields(ground, plan, cell, lod, surface);
            }
            std::vector<gen::Plant> plants;
            if (stalks && std::abs(x)<=1 && std::abs(z)<=1) {
                std::vector<const town::Road*> roads;
                const auto around = plan.roadsNear(cell, 32.);
                for (const auto& r : around.roads) roads.push_back(r.road);
                gen::addCropPlants(plants,plan,cell,roads);
            }
            lab.renderer.uploadCell(cell, lod, pack::indexedCell(ground), gen::packPlants(std::move(plants)), arriving, true);
        }
        lab.renderer.stream(256u << 20, lab.now, p);
    };
    far(1, site.at);
    if (!lab.capture(mountain, "ridge-0", 2.)) return false;
    far(0, site.at);
    if (!sample(mountain, "range", .65)) return false;
    if (!lab.capture(wall,"slope-0",lab.now)) return false;
    cells(site.at, 2, false, true);
    if (!sample(wall, "approach", .85)) return false;
    cells(site.at, 1, false, false);
    if (!sample(wall, "middle", .85)) return false;
    cells(site.at, 0, false, false);
    if (!sample(wall, "close", .85)) return false;

    cells(site.at, 1, false, false);
    if (!sample(wall, "depart", .85)) return false;
    glm::dvec2 field{};
    for (const auto& track : plan.tracks()) {
        const auto p = track.pts.back();
        gen::forEachField(plan, grid::cellAt(p.x,p.y), [&](const auto& fl) {
            if (fl.crop == town::Crop::Wheat) field = fl.centre;
        });
        if (field != glm::dvec2(0)) break;
    }
    if (field == glm::dvec2(0)) return false;
    const auto farm = hill_lab::camera({field, {.8,.6}, land.ground(field)}, 370., 0., 295., 47.);
    far(0, field);
    if (!lab.capture(farm,"farm-0",lab.now+2.)) return false;
    cells(field, 2, true, true);
    if (!sample(farm, "fields", .85)) return false;
    cells(field, 0, true, false);
    if (!sample(farm, "rows", .85)) return false;
    const auto near = hill_lab::camera({field, {.8,.6}, land.ground(field)}, 41., 0., 12., 50.);
    cells(field, 2, true, false);
    if (!lab.capture(near,"grain-0",lab.now+1.)) return false;
    cells(field,0,true,false,true);
    return sample(near, "stalks", .85);
}
}
