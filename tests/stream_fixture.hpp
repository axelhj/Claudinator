#pragma once

#include "shared_plan.hpp"
#include "world.hpp"

#include <doctest.h>
#include <chrono>
#include <thread>

namespace stream_test {

template <class Predicate>
void until(Predicate complete) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (!complete()) {
        REQUIRE(std::chrono::steady_clock::now() < deadline);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

struct Content : WorldContent {
    explicit Content(int half,const town::Plan* source=nullptr) : half(half),source(source) {}
    const town::Plan& plan() const override { return source ? *source : plan42(); }
    grid::Bounds bounds() const override { return {glm::ivec2(half)}; }
    bool urban(glm::dvec2) const override { return isUrban; }
    CellMesh makeCell(grid::CellCoord c, int lod) const override {
        if (realOrigin && c == grid::CellCoord{0, 0})
            return {c, lod, pack::indexedCell(gen::generateCell(plan(), c, lod)), {}};
        CellMesh mesh{c, lod, {}, {}};
        mesh.mesh.vertices.resize(3);
        mesh.mesh.indices = {0, 1, 2};
        return mesh;
    }
    FarMesh makeFar(const world::FarTile& t) const override { return {t, {}}; }
    int half;
    const town::Plan* source;
    bool isUrban = false, realOrigin = false;
};

}
