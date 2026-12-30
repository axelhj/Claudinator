#pragma once

#include "gen/road_mesh.hpp"
#include "shared_plan.hpp"

#include <cmath>
#include <map>
#include <set>

namespace road_mesh_test {

using namespace gen;

// Compare the projected *union*. A far mesh can lay two full-width
// ribbons across one another. The close layout cuts one of them back.
// Counting triangle area twice at the crossing misses actual coverage gaps.
struct AsphaltCoverage {
    static constexpr int side=2176; // 4 by 4 central cells and 32 m perimeter, at 0.5 m
    std::vector<unsigned char> samples=std::vector<unsigned char>(side*side);
    unsigned count=0;

    void add(glm::dvec2 origin,const std::vector<Vertex>& v) {
        const auto point=[&](glm::vec3 p){
            return 2.*(origin+glm::dvec2(p.x,p.z))+double(side/2)-glm::dvec2(.393,.581);
        };
        const auto cross=[](glm::dvec2 a,glm::dvec2 b){return a.x*b.y-a.y*b.x;};
        for (std::size_t k=0;k<v.size();k+=3) {
            if (v[k].material!=unsigned(Material::Asphalt) || v[k].normal.y<.5f) continue;
            const auto a=point(v[k].pos),b=point(v[k+1].pos),c=point(v[k+2].pos);
            const auto lo=glm::max(glm::ivec2(0),glm::ivec2(glm::ceil(glm::min(a,glm::min(b,c)))));
            const auto hi=glm::min(glm::ivec2(side-1),glm::ivec2(glm::floor(glm::max(a,glm::max(b,c)))));
            const auto u=b-a,w=c-a;
            const double area=cross(u,w);
            if (std::abs(area)<1.e-9) continue;
            for (int j=lo.y;j<=hi.y;++j) for (int i=lo.x;i<=hi.x;++i) {
                auto& cell=samples[std::size_t(j)*side+i];
                if (cell) continue;
                const auto p=glm::dvec2(i,j)-a;
                const double x=cross(p,w)/area,y=cross(u,p)/area;
                if (x>=0. && y>=0. && x+y<=1.) {cell=1; ++count;}
            }
        }
    }

    double area() const { return count*.25; }
    double difference(const AsphaltCoverage& other) const {
        unsigned delta=0;
        for (std::size_t i=0;i<samples.size();++i) if (samples[i]!=other.samples[i]) ++delta;
        return delta*.25;
    }
};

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
