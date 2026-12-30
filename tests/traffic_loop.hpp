#pragma once
#include "traffic/driver.hpp"
#include "gen/cell.hpp"
#include "physics.hpp"

namespace {

inline traffic::Lanes squareLoop(int degree, double radius = 8.0) {
    traffic::Lanes g;
    const glm::dvec2 c[4] = {{-50, -50}, {50, -50}, {50, 50}, {-50, 50}};
    const auto add = [&](std::vector<glm::dvec2> pts, bool link, int node) {
        traffic::Lane l;
        l.pts = std::move(pts);
        l.at.assign(l.pts.size(), 0.0);
        for (std::size_t i = 1; i < l.pts.size(); ++i) l.at[i] = l.at[i - 1] + glm::length(l.pts[i] - l.pts[i - 1]);
        l.link = link, l.node = node, l.speed = link ? 6.0f : 12.0f;
        g.lanes.push_back(l);
    };
    for (int i = 0; i < 4; ++i) {
        g.nodes.push_back({c[(i + 1) % 4], degree, radius});
        const glm::dvec2 a = c[i], b = c[(i + 1) % 4], d = glm::normalize(b - a);
        add({a + d * radius, b - d * radius}, false, i);
    }
    for (int i = 0; i < 4; ++i) {
        const glm::dvec2 p0 = g.lanes[std::size_t(i)].pts.back(), p1 = g.lanes[std::size_t((i + 1) % 4)].pts.front();
        const glm::dvec2 corner = c[(i + 1) % 4];
        std::vector<glm::dvec2> pts;
        for (int k = 0; k <= 8; ++k) {
            const double t = k / 8.0;
            pts.push_back((1 - t) * (1 - t) * p0 + 2 * (1 - t) * t * corner + t * t * p1);
        }
        add(pts, true, i);
        g.lanes[std::size_t(i)].next = {4 + i};
        g.lanes.back().next = {(i + 1) % 4};
    }
    for (int i = 0; i < 8; ++i) g.byCell[(std::uint64_t(std::uint32_t(-1)) << 32) | std::uint32_t(-1)].push_back(i);
    for (const grid::CellCoord cell : {grid::CellCoord{0, 0}, grid::CellCoord{-1, 0}, grid::CellCoord{0, -1}})
        for (int i = 0; i < 4; ++i)
            g.byCell[(std::uint64_t(std::uint32_t(cell.x)) << 32) | std::uint32_t(cell.z)].push_back(i);
    return g;
}

inline traffic::Sense sense(const phys::Vehicle& car) {
    const glm::mat4 b = car.body(1.0f);
    traffic::Sense s;
    s.pos = {b[3].x, b[3].z};
    s.forward = glm::normalize(glm::vec2(b[2].x, b[2].z));
    s.speed = car.forwardSpeed();
    s.bike = gen::isBike(car.spec().model);
    s.upright = b[1].y > 0.5f;
    return s;
}

inline void flatJunctions(phys::World& w) {
    for (int cx : {-1, 0})
        for (int cz : {-1, 0}) {
            gen::CellColliders c;
            c.cell = {cx, cz};
            c.triangles = {{0, 0, 0}, {0, 0, 256}, {256, 0, 0}, {256, 0, 0}, {0, 0, 256}, {256, 0, 256}};
            w.addStatic(c);
        }
}

}
