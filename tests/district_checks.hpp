#pragma once
#include "parking_sites.hpp"
#include "traffic/lanes.hpp"

static void checkDistrictStreets() {
    const auto& plan = plan42();
    const glm::dvec2 camera(-24443.7, 9536.2);
    const auto cell = grid::cellAt(camera.x, camera.y);
    const auto view = plan.roadsNear(cell, 90.);
    const traffic::GraphRoads graph(plan, &view);
    const town::Road* avenue = nullptr;
    for (const auto& road : graph.roads()) {
        if (!road.grade) continue;
        for (std::size_t k = 1; k < road.pts.size(); ++k)
            if (town::segmentDistance(camera, road.pts[k - 1], road.pts[k]) < 4.) avenue = &road;
    }
    REQUIRE(avenue);
    int junctions = 0;
    for (const auto& road : graph.roads()) {
        if (road.grade) continue;
        for (const auto p : road.pts) {
            if (glm::distance(camera, p) > 60.) continue;
            if (std::find(avenue->pts.begin(), avenue->pts.end(), p) != avenue->pts.end()) ++junctions;
        }
    }
    CHECK(junctions == 2);
    RoadMeshes mesh;
    for (std::size_t k = 1; k < avenue->pts.size(); ++k) {
        const auto a = avenue->pts[k - 1], b = avenue->pts[k];
        if (town::segmentDistance(camera, a, b) > 60.) continue;
        const auto axis = glm::normalize(b - a);
        for (double s = .25; s < glm::distance(a, b); s += .5) {
            const auto p = a + s * axis;
            if (glm::distance(p, camera) > 60.) continue;
            for (double lane : {-2.7, 0., 2.7}) {
                const auto q = p + lane * glm::dvec2(-axis.y, axis.x);
                CAPTURE(q.x); CAPTURE(q.y);
                REQUIRE_FALSE(mesh.covered(q, Material::Paving));
                REQUIRE(mesh.covered(q, Material::Asphalt));
                CHECK(std::abs(mesh.top - avenue->gradeAt(town::arcLength(*avenue, p)) - .045) < .055);
            }
        }
    }
    const auto lots = plan.plotsAt(cell);
    for (const auto& ref : lots.plots) {
        const auto& plot = *ref.plot;
        for (const auto& road : view.roads)
            CHECK(town::footprintClearOfRoad(plot.centre, plot.front, plot.size * .5, *road.road));
    }
}

#include "gen/vegetation.hpp"
#include "gen/trails.hpp"

static void checkCityParks() {
    const auto& plan = plan42();
    const auto centre = plan.metro().metros().front().centre;
    bool downtown = false, bank = false;
    for (const auto& park : plan.parks()) {
        if (park.metro != 0) continue;
        const bool core = glm::distance(centre, park.centre) < 1800.;
        if (!core && park.promenade.empty()) continue;
        const auto cell = grid::cellAt(park.centre.x, park.centre.y);
        std::vector<Vertex> monument;
        addMonument(monument, plan, cell, 0);
        CHECK_FALSE(monument.empty());
        const auto origin = grid::cellOrigin(cell);
        const auto instances = plantCell(plan, cell, 0);
        int mature = 0;
        for (const auto& group : instances.groups) {
            if (int(group.model) >= kFirstBush) continue;
            float top = 0.f;
            for (const auto& v : plantMesh(group.model, 0)) top = std::max(top, v.pos.y);
            for (auto k = group.first; k < group.first + group.count; ++k) {
                const auto& tree = instances.data[k];
                const auto p = origin + glm::dvec2(tree.pos.x, tree.pos.z);
                if (park.coverage(p) < .6f) continue;
                if (tree.scale * top >= 30.f) ++mature;
                CHECK_FALSE(onTrail(&park, p, .6));
            }
        }
        CAPTURE(park.centre.x);
        CAPTURE(park.centre.y);
        CHECK(mature > 0);
        downtown |= core;
        bank |= !park.promenade.empty();
        for (const auto p : park.promenade) {
            const auto water = plan.island().watershed().sample(p);
            REQUIRE(water);
            CHECK(water->signedBankDistance >= 5.);
            CHECK(water->signedBankDistance <= 22.);
            CHECK(gen::onTrail(&park, p, 2.));
        }
    }
    CHECK(downtown);
    CHECK(bank);
}
