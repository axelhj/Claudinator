#pragma once

#include "gen/cell.hpp"
#include "gen/plants.hpp"
#include "plan.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace gen {

struct PlantSite {
    const town::Plan& plan;
    grid::CellCoord cell;
    glm::dvec2 origin;
    std::vector<Plant> out;
    std::vector<const town::Road*> roads;
    std::vector<Placement> buildings;
    bool bushes = true;
    std::vector<town::Plot> squares;
    bool onSquare(glm::dvec2 p, double margin) const {
        for (const auto& s : squares) {
            const glm::dvec2 d = p - s.centre, h = s.size * 0.5 + margin;
            if (std::abs(glm::dot(d, s.right())) < h.x && std::abs(glm::dot(d, s.front)) < h.y) return true;
        }
        return false;
    }
    bool owns(glm::dvec2 p) const { return grid::cellAt(p.x, p.y) == cell; }
    void bench(glm::dvec2 p, glm::dvec2 dir, double base) {
        out.push_back({Model::Bench, {float(p.x - origin.x), float(base), float(p.y - origin.y)},
                       float(std::atan2(dir.x, dir.y)), 1.0f, glm::vec3(1.0f)});
    }
    bool clearOfTrees(glm::dvec2 p, double room) const {
        const glm::vec2 q(p - origin);
        for (const Plant& t : out)
            if (int(t.model) < kFirstBush && glm::length(glm::vec2(t.pos.x, t.pos.z) - q) < room) return false;
        return true;
    }
    void put(Model m, glm::dvec2 p, Rng& r, float scale = 1.0f) {
        const float g = float(plan.island().ground(p));
        const float tone = r.uniform(0.9f, 1.1f);
        out.push_back({m, {float(p.x - origin.x), g, float(p.y - origin.y)},
                       r.uniform(0.0f, 2.0f * std::numbers::pi_v<float>), scale * r.uniform(0.7f, 1.15f),
                       glm::vec3(tone * r.uniform(0.95f, 1.05f), tone, tone * r.uniform(0.9f, 1.05f))});
    }
    bool clear(glm::dvec2 p, double margin, float room = 0.8f, const town::Road* except = nullptr) const {
        if (plan.island().quarryReserved(p,margin)) return false;
        for (const town::Road* road : roads)
            for (std::size_t k = 1; k < road->pts.size() && road != except; ++k)
                if (town::segmentDistance(p, road->pts[k - 1], road->pts[k]) < road->halfCorridor() + margin)
                    return false;
        const glm::vec2 q(p - origin);
        for (const Placement& b : buildings) {
            if (b.walk.covers(q-b.centre,std::max(.82f,float(margin)*.85f)) || b.drive.covers(q-b.centre,std::max(.82f,float(margin)*.85f))) return false;
            const glm::vec2 d = q - b.centre, right(b.forward.y, -b.forward.x);
            const glm::vec2 l(glm::dot(d, right), glm::dot(d, b.forward));
            if (b.patio.present() && b.patio.distance(l)<room+1.15f) return false;
            if (glm::all(glm::greaterThan(l, b.grounds().min - room)) &&
                glm::all(glm::lessThan(l, b.grounds().max + room)))
                return false;
        }
        return true;
    }
};

}
