#include "mesh.hpp"
#include "mesh_checks.hpp"

#include <doctest.h>

#include <cmath>

using namespace mesh_checks;

TEST_CASE("box: closed, outward, exact volume, face masks") {
    std::vector<Vertex> v;
    MeshBuilder m(v);
    m.box({1, 2, 3}, {1.0f, 2.0f, 0.5f});
    CHECK(v.size() == 36);
    checkValid(v);
    CHECK(glm::length(netArea(v)) < 1e-4f);
    CHECK(volume(v) == doctest::Approx(8.0f * 1.0f * 2.0f * 0.5f));
    checkOutward(v, {1, 2, 3});

    v.clear();
    m.box({0, 1, 0}, {1, 1, 1}, kNoBottom);
    CHECK(v.size() == 30);
    for (const Vertex& x : v) CHECK(x.normal.y > -0.5f);
}

TEST_CASE("footprint walls: right x up = out, out points away, corners chain") {
    const glm::vec2 lo{-3, 2}, hi{5, 8};
    const auto walls = footprintWalls(lo, hi, 1.0f);
    const glm::vec3 centre{1, 1, 5};
    for (int i = 0; i < 4; ++i) {
        const Frame& f = walls[i].frame;
        CHECK(glm::length(glm::cross(f.right, f.up) - f.out) < 1e-6f);
        CHECK(glm::dot(f.at(walls[i].width * 0.5f, 0) - centre, f.out) > 0.0f);
        CHECK(glm::length(f.at(walls[i].width, 0) - walls[(i + 1) % 4].frame.origin) < 1e-5f);
    }
    CHECK(walls[0].width == 8.0f);
    CHECK(walls[1].width == 6.0f);
}

TEST_CASE("block in a wall frame is a closed outward solid") {
    const Frame f = footprintWalls({0, 0}, {6, 4}, 0.0f)[1].frame;                
    std::vector<Vertex> v;
    MeshBuilder m(v);
    m.block(f, {{1, 1}, {2, 3}}, -0.2f, 0.3f, kAllFaces);
    checkValid(v);
    CHECK(glm::length(netArea(v)) < 1e-4f);
    CHECK(volume(v) == doctest::Approx(1.0f * 2.0f * 0.5f));
    checkOutward(v, f.at(1.5f, 2.0f, 0.05f));
}

TEST_CASE("insetFrame: wall area = outer - hole, reveal faces into the hole") {
    const Frame f = footprintWalls({0, 0}, {8, 8}, 0.0f)[2].frame;                
    const Rect outer{{0, 0}, {4, 3.5f}}, hole{{1, 0.9f}, {3, 2.7f}};
    std::vector<Vertex> v;
    MeshBuilder m(v);
    m.insetFrame(f, outer, hole, 0.15f);
    checkValid(v);
    float wall = 0.0f, side = 0.0f;
    const glm::vec3 inside = f.at(hole.centre().x, hole.centre().y, -0.075f);
    forEachTriangle(v, [&](const Vertex& a, const Vertex& b, const Vertex& c) {
        const float area = triArea(a, b, c);
        if (glm::dot(a.normal, f.out) > 0.999f) wall += area;
        else {
            side += area;
            CHECK(glm::dot(inside - (a.pos + b.pos + c.pos) / 3.0f, a.normal) > 0.0f);
        }
    });
    CHECK(wall == doctest::Approx(4.0f * 3.5f - 2.0f * 1.8f));
    CHECK(side == doctest::Approx(2.0f * (2.0f + 1.8f) * 0.15f));
}

TEST_CASE("archedInset: wall area = outer - arched opening") {
    const Frame f;
    const Rect outer{{0, 0}, {3, 4}}, hole{{0.75f, 1.0f}, {2.25f, 3.5f}};
    std::vector<Vertex> v;
    MeshBuilder m(v);
    m.archedInset(f, outer, hole, 0.1f, 8);
    checkValid(v);
    const auto outline = MeshBuilder::archOutline(hole, 8);
    float opening = 0.0f;             
    for (std::size_t i = 0; i < outline.size(); ++i) {
        const glm::vec2 p = outline[i], q = outline[(i + 1) % outline.size()];
        opening += 0.5f * (p.x * q.y - q.x * p.y);
    }
    CHECK(opening > 0.0f);                      
    float wall = 0.0f;
    forEachTriangle(v, [&](const Vertex& a, const Vertex& b, const Vertex& c) {
        if (a.normal.z > 0.999f) wall += triArea(a, b, c);
    });
    CHECK(wall == doctest::Approx(3.0f * 4.0f - opening).epsilon(1e-4));
}

TEST_CASE("gable roofs along either axis: closed prisms") {
    for (const bool alongX : {true, false}) {
        std::vector<Vertex> v;
        MeshBuilder m(v);
        const Surface siding{Material::Clapboard};
        m.gableRoof({0, 0}, {10, 6}, 5.0f, 3.0f, alongX, 0.5f, &siding);
        checkValid(v);
        CHECK(glm::length(netArea(v)) < 1e-3f);
                                                                                
        const float ridge = alongX ? 10.0f : 6.0f, across = (alongX ? 6.0f : 10.0f) + 1.0f;
        CHECK(volume(v) == doctest::Approx(ridge * across * 3.0f * 0.5f));
        checkOutward(v, {5, 6, 3});
        int gableVerts = 0;
        for (const Vertex& x : v) gableVerts += x.material == std::uint32_t(Material::Clapboard);
        CHECK(gableVerts == 6);
    }
}

TEST_CASE("hip roofs: closed, volume = prism + end pyramid") {
    for (const glm::vec2 size : {glm::vec2(10, 6), glm::vec2(6, 10), glm::vec2(8, 8)}) {
        std::vector<Vertex> v;
        MeshBuilder m(v);
        m.hipRoof({0, 0}, size, 4.0f, 2.0f);
        checkValid(v);
        CHECK(glm::length(netArea(v)) < 1e-3f);
        const float L = std::max(size.x, size.y), D = std::min(size.x, size.y), h = 2.0f;
        CHECK(volume(v) == doctest::Approx(D * h * (L - D) * 0.5f + D * D * h / 3.0f));
        checkOutward(v, {size.x * 0.5f, 4.5f, size.y * 0.5f});
    }
}

TEST_CASE("cylinder and cone: closed, polygon-exact volume, smooth normals") {
    const int n = 12;
    const float r = 1.5f, h = 4.0f;
    const float base = 0.5f * n * r * r * std::sin(2.0f * 3.14159265f / n);               
    std::vector<Vertex> v;
    MeshBuilder m(v);
    m.cylinder({2, 0, 3}, r, h, n);
    checkValid(v, 0.8f);
    CHECK(glm::length(netArea(v)) < 1e-3f);
    CHECK(volume(v) == doctest::Approx(base * h));
    checkOutward(v, {2, 2, 3});

    v.clear();
    m.cone({0, 1, 0}, r, h, n);
    checkValid(v, 0.5f);
    CHECK(glm::length(netArea(v)) < 1e-3f);
    CHECK(volume(v) == doctest::Approx(base * h / 3.0f));
    checkOutward(v, {0, 2, 0});
}

TEST_CASE("trim band is a closed ring outside the footprint") {
    std::vector<Vertex> v;
    MeshBuilder m(v);
    m.trimBand({0, 0}, {4, 2}, 3.0f, 3.5f, 0.25f);
    checkValid(v);
    CHECK(glm::length(netArea(v)) < 1e-4f);
    CHECK(volume(v) == doctest::Approx((4.5f * 2.5f - 4.f * 2.f) * 0.5f));
    for (std::size_t i = 0; i < v.size(); i += 3) {
        const auto c = (v[i].pos + v[i+1].pos + v[i+2].pos) / 3.f;
        CHECK((c.x <= 0.f || c.x >= 4.f || c.z <= 0.f || c.z >= 2.f));
    }
}

TEST_CASE("repeatAlong fits whole slots") {
    const Repeat a = repeatAlong(10.0f, 3.0f);
    CHECK(a.count == 3);
    CHECK(a.step == doctest::Approx(10.0f / 3.0f));
    CHECK(a.centre(0) == doctest::Approx(10.0f / 6.0f));
    CHECK(repeatAlong(1.0f, 3.0f).count == 1);
}

TEST_CASE("surface and window id are stamped on every vertex") {
    std::vector<Vertex> v;
    MeshBuilder m(v);
    m.surface = {Material::Brick, {0.5f, 0.6f, 0.7f}};
    m.windowId = 77;
    m.face(Frame{}, {{0, 0}, {1, 1}});
    REQUIRE(v.size() == 6);
    for (const Vertex& x : v) {
        CHECK(x.material == std::uint32_t(Material::Brick));
        CHECK(x.windowId == 77);
        CHECK(x.color.y == 0.6f);
    }
}
