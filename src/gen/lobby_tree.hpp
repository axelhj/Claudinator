#pragma once
#include "mesh.hpp"
#include "rng.hpp"

namespace gen {

inline void lobbyTree(MeshBuilder& m, glm::vec3 base, std::uint64_t seed) {
    Rng r(seed);
    m.surface = {Material::TrimPaint, {.24f, .13f, .065f}};
    m.cylinder(base, .085f, 2.46f, 8);
    for (int i = 0; i < 13; ++i) {
        const float t = float(i) / 12;
        const float angle = 2.4f * i;
        const glm::vec3 axis(std::cos(angle), 0, std::sin(angle));
        const auto start = base + glm::vec3(0, .84f + t * 1.54f, 0);
        const auto end = start + axis * (.76f - .57f * t) + glm::vec3(0, .64f, 0);
        const auto run = glm::normalize(end - start);
        const glm::vec3 across(axis.z, 0, -axis.x);
        m.surface = {Material::TrimPaint, {.28f, .155f, .072f}};
        m.block({start, run, across, glm::cross(run, across)}, {{0, -.024f}, {glm::length(end - start), .024f}}, -.024f, .024f);
        for (int j = 0; j < 42; ++j) {
            const float theta = r.uniform(0, 6.283f);
            const glm::vec3 radial(std::cos(theta), 0, std::sin(theta));
            const auto c = end + radial * r.uniform(.04f, .41f) + glm::vec3(0, r.uniform(-.27f, .31f), 0);
            const auto u = radial * .19f + glm::vec3(0, r.uniform(-.14f, .15f), 0);
            const glm::vec3 v(radial.z * .105f, .046f, -radial.x * .105f);
            m.surface = {Material::TrimPaint, glm::vec3(.17f, .38f, .105f) * r.uniform(.52f, 1.48f)};
            for (float sign : {-1.f, 1.f})
                m.quad(c - u, c + sign * v, c + u, c - sign * v, {0, 0}, {0, 1}, {1, 1}, {1, 0});
        }
    }
}

} // namespace gen
