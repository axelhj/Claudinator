#include "ground_surface.hpp"

#include <doctest.h>
#include <bit>

namespace {
pack::Mesh slope() {
    pack::Mesh mesh;
    for (const auto p : {glm::vec3(0, 10, 0), {32, 18, 0}, {0, 26, 32}, {32, 34, 32}})
        mesh.vertices.push_back({p, {}, 0, 0, 0});
    mesh.indices = {0, 1, 2, 1, 3, 2};
    return mesh;
}
}

TEST_CASE("ground profile samples triangle interiors, shared edges and outer bounds") {
    const terrain::GroundSurface ground(slope());
    REQUIRE(ground.height({8, 8}));
    CHECK(*ground.height({8, 8}) == doctest::Approx(16));
    CHECK(*ground.height({16, 16}) == doctest::Approx(22));
    CHECK(*ground.height({32, 32}) == doctest::Approx(34));
    CHECK_FALSE(ground.height({-1, 0}));
    CHECK_FALSE(ground.height({33, 32}));
}

TEST_CASE("ground morph preserves global height through origin changes and interrupted transitions") {
    auto old = slope();
    terrain::morphGround(old, {0, 0, 0}, nullptr);
    for (auto& v : old.vertices) v.windowId = std::bit_cast<std::uint32_t>(v.pos.y - 8.0f);
    const terrain::GroundSurface previous(old, true);
    auto next = slope();
    for (auto& v : next.vertices) { v.pos.x -= 4; v.pos.z -= 4; v.pos.y += 6; }
    terrain::morphGround(next, {4, 3, 4}, &previous, {0, 0, 0}, 0.5f);
    const terrain::GroundSurface moving(next, true);
    CHECK(*moving.height({4, 4}, 0) + 3 == doctest::Approx(12));
    CHECK(*moving.height({4, 4}, 1) + 3 == doctest::Approx(25));
    CHECK(*moving.height({4, 4}, 0.5f) + 3 == doctest::Approx(18.5f));
}

TEST_CASE("ground profile ignores vertical skirts and non-ground geometry") {
    auto mesh = slope();
    mesh.vertices.push_back({{0, -100, 0}, {}, 0, 0, 0});
    mesh.indices.insert(mesh.indices.end(), {0, 1, 4});
    for (int i = 0; i < 3; ++i) {
        auto vertex = mesh.vertices[std::size_t(i)];
        vertex.pos.y += 100;
        vertex.normalMaterial = std::uint32_t(Material::Concrete) << 24;
        mesh.vertices.push_back(vertex);
    }
    mesh.indices.insert(mesh.indices.end(), {5, 6, 7});
    const terrain::GroundSurface ground(mesh);
    CHECK(*ground.height({8, 8}) == doctest::Approx(16));
}
