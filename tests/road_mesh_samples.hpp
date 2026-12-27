#pragma once

#include "gen/road_mesh.hpp"
#include "shared_plan.hpp"

#include <cmath>
#include <map>
#include <set>

namespace road_mesh_test {

using namespace gen;

struct RoadMeshes {
    struct Cell {
        std::vector<Vertex> v;
        std::map<std::pair<int, int>, std::vector<std::uint32_t>> grid;
    };
    const town::Plan& plan = plan42();
    bool mixLods = false;
    std::map<std::pair<int, int>, Cell> cells;
    const Cell& cell(std::pair<int, int> key) {
        auto it = cells.find(key);
        if (it != cells.end()) return it->second;
        Cell c;
        const int lod = mixLods && (key.first + key.second) % 2 != 0 ? 2 : 0;
        addRoads(c.v, plan, {key.first, key.second}, lod);
        for (std::uint32_t i = 0; i + 2 < c.v.size(); i += 3) {
            if (c.v[i].normal.y < 0.5f) continue;
            glm::vec3 lo = glm::min(glm::min(c.v[i].pos, c.v[i + 1].pos), c.v[i + 2].pos);
            glm::vec3 hi = glm::max(glm::max(c.v[i].pos, c.v[i + 1].pos), c.v[i + 2].pos);
            for (int z = int(std::floor(lo.z / 4.0f)); z <= int(std::floor(hi.z / 4.0f)); ++z)
                for (int x = int(std::floor(lo.x / 4.0f)); x <= int(std::floor(hi.x / 4.0f)); ++x) c.grid[{x, z}].push_back(i);
        }
        return cells.emplace(key, std::move(c)).first->second;
    }
    float top = -1e9f;
    bool covered(glm::dvec2 p, Material m, float ceiling = 1e9f) {
        top = -1e9f;
        bool hit = false;
        std::set<std::pair<int, int>> keys;
        for (const double dx : {-25.0, 0.0, 25.0})
            for (const double dz : {-25.0, 0.0, 25.0}) {
                const grid::CellCoord c = grid::cellAt(p.x + dx, p.y + dz);
                keys.insert({c.x, c.z});
            }
        for (const auto& key : keys) {
            const Cell& c = cell(key);
            const glm::dvec2 q = p - grid::cellOrigin({key.first, key.second});
            const auto bucket = c.grid.find({int(std::floor(q.x / 4.0)), int(std::floor(q.y / 4.0))});
            if (bucket == c.grid.end()) continue;
            const std::vector<Vertex>& v = c.v;
            for (const std::uint32_t i : bucket->second) {
                if (v[i].material != std::uint32_t(m)) continue;
                const glm::dvec2 a(v[i].pos.x, v[i].pos.z), b(v[i + 1].pos.x, v[i + 1].pos.z),
                    d(v[i + 2].pos.x, v[i + 2].pos.z);
                const auto side = [&](glm::dvec2 p0, glm::dvec2 p1) {
                    return (p1.x - p0.x) * (q.y - p0.y) - (p1.y - p0.y) * (q.x - p0.x);
                };
                const double s0 = side(a, b), s1 = side(b, d), s2 = side(d, a);
                if ((s0 >= 0 && s1 >= 0 && s2 >= 0) || (s0 <= 0 && s1 <= 0 && s2 <= 0)) {
                    const double w = s0 + s1 + s2;
                    if (w == 0.) continue;
                    const float y = float((s1 * v[i].pos.y + s2 * v[i + 1].pos.y + s0 * v[i + 2].pos.y) / w);
                    if (y > ceiling) continue;
                    hit = true;
                    top = std::max(top, y);
                }
            }
        }
        return hit;
    }
};

}
