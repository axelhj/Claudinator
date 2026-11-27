#include "gen/road_mesh.hpp"

#include <doctest.h>

using namespace gen;

namespace {

// Horizontal area (m²) of the up-facing asphalt triangles.
double asphaltArea(const std::vector<Vertex>& v) {
    double area = 0.0;
    for (std::size_t i = 0; i + 2 < v.size(); i += 3) {
        if (v[i].material != std::uint32_t(Material::Asphalt) || v[i].normal.y < 0.5f) continue;
        const glm::dvec2 a(v[i].pos.x, v[i].pos.z), b(v[i + 1].pos.x, v[i + 1].pos.z),
            c(v[i + 2].pos.x, v[i + 2].pos.z);
        area += std::abs((b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y)) * 0.5;
    }
    return area;
}

}  // namespace

TEST_CASE("road meshes: on top of the ground, the same roads at every LOD") {
    const town::Plan plan(42);
    double area[2] = {0.0, 0.0};
    for (int z = -2; z <= 1; ++z)
        for (int x = -2; x <= 1; ++x) {
            const grid::CellCoord c{x, z};
            const glm::dvec2 o = grid::cellOrigin(c);
            for (int lod = 0; lod < 2; ++lod) {
                std::vector<Vertex> v;
                addRoads(v, plan, c, lod);
                CHECK(v.size() % 3 == 0);
                area[lod] += asphaltArea(v);
                if (lod != 0) continue;
                for (const Vertex& p : v)  // (the grass banks dip under the ground)
                    if (p.normal.y > 0.9f && p.material != std::uint32_t(Material::Ground))
                        CHECK(p.pos.y >= plan.island().ground(o + glm::dvec2(p.pos.x, p.pos.z)));
            }
        }
    CHECK(area[0] > 20000.0);  // downtown streets, ring and spokes
    CHECK(area[1] == doctest::Approx(area[0]).epsilon(0.02));
}
