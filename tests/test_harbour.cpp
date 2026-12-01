#include "gen/boat.hpp"
#include "gen/harbour.hpp"
#include "mesh.hpp"
#include "shared_plan.hpp"

#include <doctest.h>

TEST_CASE("harbours put road gates inland and berth the boats in navigable water") {
    const auto& plan = plan42();
    REQUIRE(plan.harbours().size() == 2);
    for (const auto& harbour : plan.harbours()) {
        CAPTURE(harbour.terminal());
        CHECK(harbour.roadAccess);
        CHECK(plan.island().shore(harbour.gate()) > 25.0);
        CHECK(plan.island().ground(harbour.gate()) == doctest::Approx(harbour.deck - 0.12));
        bool roadAtGate = false;
        for (const auto& road : plan.roads().roads)
            for (const auto& point : road.pts) roadAtGate |= glm::distance(point, harbour.gate()) < 2.0;
        CHECK(roadAtGate);
        const auto water = harbour.at(0.0, harbour.terminal() ? 68.0 : 61.0);
        CHECK(plan.island().ground(water) < (harbour.terminal() ? -8.0 : -2.0));
        CHECK(glm::length(harbour.sea) == doctest::Approx(1.0));

        const auto centre = grid::cellAt(harbour.shore.x, harbour.shore.y);
        std::size_t supports = 0, vertices = 0, ramps = 0;
        for (int z = -1; z <= 1; ++z)
            for (int x = -1; x <= 1; ++x) {
                const grid::CellCoord cell{centre.x + x, centre.z + z};
                gen::CellColliders shapes;
                shapes.cell = cell;
                gen::harbourColliders(shapes, plan);
                supports += shapes.boxes.size();
                ramps += shapes.triangles.size();
                std::vector<Vertex> mesh;
                gen::addHarbours(mesh, plan, cell, 2);
                vertices += mesh.size();
            }
        CHECK(supports > 40);
        CHECK(vertices > 3000);
        if (!harbour.terminal()) CHECK(ramps == 4 * 6);
    }
}

TEST_CASE("boat models sit across their waterline and give the bow room") {
    for (const auto kind : {gen::BoatKind::Freighter, gen::BoatKind::Motor, gen::BoatKind::Sail}) {
        const auto size = gen::boatSize(kind);
        std::vector<Vertex> vertices;
        MeshBuilder m(vertices);
        gen::addBoat(m, kind, 42, 0);
        REQUIRE(!vertices.empty());
        const auto [low, high] = std::minmax_element(vertices.begin(), vertices.end(), [](const Vertex& a, const Vertex& b) {
            return a.pos.y < b.pos.y;
        });
        CHECK(low->pos.y == doctest::Approx(-size.draft));
        CHECK(high->pos.y > size.deck);
        for (const auto& x : vertices)
            REQUIRE(glm::dot(x.normal, x.normal) == doctest::Approx(1.0f).epsilon(0.001f));
    }
}
