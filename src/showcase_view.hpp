#pragma once

#include "gen/cell.hpp"
#include "views.hpp"

inline town::RegionFrame showcaseFrame(std::uint32_t seed, town::Showcase showcase) {
    return {.id = 1, .worldSeed = seed, .terrainSeed = seed,
            .bounds = {glm::ivec2(showcase == town::Showcase::Airports ? 3200 : 64)}};
}

inline views::View showcaseShopView(const town::Plan& plan, views::View view) {
    double nearest = 1e9;
    for (int x = -2; x <= 1; ++x) {
        const grid::CellCoord cell{x, -1};
        const auto origin = grid::cellOrigin(cell);
        for (const auto& building : gen::planCell(plan, cell)) {
                if (building.type != gen::BuildingType::Loft || building.forward.y < 0.5f) continue;
            const auto centre = origin + glm::dvec2(building.centre);
            const double distance = glm::length(centre);
            if (distance >= nearest) continue;
            nearest = distance;
            const auto forward = glm::dvec2(building.forward);
            const glm::dvec2 right(forward.y, -forward.x);
            const auto facade = centre + forward * double(building.footprint.max.y);
            const auto eye = facade + forward * 11.0 - right * 2.0;
            view.pos = {float(eye.x), view.pos.y, float(eye.y)};
            view.target = {float(facade.x), view.target.y, float(facade.y)};
        }
    }
    return view;
}
