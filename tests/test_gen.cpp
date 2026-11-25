// Building-generator tests: every window kind and building type makes a valid mesh.
#include "gen/windows.hpp"
#include "mesh_checks.hpp"

#include <doctest.h>

using namespace gen;
using namespace mesh_checks;

namespace {

const Frame kWall = footprintWalls({0, 0}, {12, 10}, 0.0f)[1].frame;  // +x wall, rotated
const Rect kCell{{2.0f, 3.5f}, {5.0f, 7.0f}};                      // a bay of the 2nd storey
const Surface kBrick{Material::Brick};

}  // namespace

TEST_CASE("windowId layout: never 0, class in bits 28..30, bit 31 clear") {
    for (std::uint64_t s = 0; s < 200; ++s)
        for (const Glass g : {Glass::Home, Glass::Office, Glass::Shop, Glass::Curtain}) {
            const std::uint32_t id = windowId(s, g);
            CHECK(id != 0);
            CHECK((id >> 28) == std::uint32_t(g));
        }
    CHECK(windowId(1, Glass::Home) != windowId(2, Glass::Home));
}

TEST_CASE("every window kind: opening inside its cell, valid modules at LOD0 and LOD1") {
    for (int k = 0; k < kWindowKinds; ++k) {
        CAPTURE(k);
        Rng r(rng::hash(3, k));
        const WindowSpec s = randomWindow(r, WindowKind(k));
        const Rect o = openingIn(kCell, s);
        CHECK(o.min.x >= kCell.min.x - 1e-5f);
        CHECK(o.max.x <= kCell.max.x + 1e-5f);
        CHECK(o.min.y >= kCell.min.y - 1e-5f);
        CHECK(o.max.y <= kCell.max.y + 1e-5f);
        CHECK(o.w() > 0.3f);
        CHECK(o.h() > 0.3f);

        std::vector<Vertex> lod0, lod1;
        MeshBuilder m0(lod0), m1(lod1);
        const std::uint32_t id = windowId(k, s.glass);
        if (WindowKind(k) == WindowKind::Bay) {
            addBay(m0, kWall, kCell, s, kBrick, kBrick, id, 0);
            addBay(m1, kWall, kCell, s, kBrick, kBrick, id, 1);
        } else if (WindowKind(k) == WindowKind::Dormer) {
            addDormer(m0, kWall, 6.0f, 7.0f, 1.5f, s, kBrick, kBrick, id, 0);
            addDormer(m1, kWall, 6.0f, 7.0f, 1.5f, s, kBrick, kBrick, id, 1);
        } else {
            addWindowModule(m0, kWall, kCell, s, kBrick, id, 0);
            addWindowModule(m1, kWall, kCell, s, kBrick, id, 1);
        }
        checkValid(lod0);
        checkValid(lod1);
        CHECK(lod1.size() * 3 < lod0.size());
        // Glass carries the id and a 0..1 uv over the opening; nothing else has an id.
        int glass = 0;
        for (const Vertex& v : lod0) {
            if (v.material != std::uint32_t(Material::Glass)) {
                CHECK(v.windowId == 0);
                continue;
            }
            ++glass;
            CHECK(v.windowId != 0);
            CHECK(v.uv.x >= -1e-4f);
            CHECK(v.uv.x <= 1.0001f);
            CHECK(v.uv.y >= -1e-4f);
            CHECK(v.uv.y <= 1.0001f);
        }
        CHECK((glass > 0) == (WindowKind(k) != WindowKind::RollUp));
    }
}

TEST_CASE("randomWindow is deterministic") {
    Rng a(99), b(99);
    const WindowSpec x = randomWindow(a, WindowKind::Sash), y = randomWindow(b, WindowKind::Sash);
    CHECK(x.width == y.width);
    CHECK(x.cols == y.cols);
    CHECK(x.shutters == y.shutters);
}

TEST_CASE("window showcase builds") {
    std::vector<Vertex> v;
    buildWindowShowcase(v, -30.0f);
    checkValid(v);
}
