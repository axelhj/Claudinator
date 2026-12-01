// Coastal facilities planned before the adjacent cells stream.
#pragma once

#include "grid.hpp"
#include "terrain.hpp"

#include <glm/glm.hpp>

#include <cmath>
#include <vector>

namespace town {

struct Airfield;
struct Neighbourhood;
struct RoadNet;
struct Town;
class MetroLayout;

enum class HarbourKind { Terminal, Marina };

struct Harbour {
    HarbourKind kind;
    glm::dvec2 shore, sea;  // shoreline point and unit seaward direction
    double halfWidth, yardDepth, deck;
    bool roadAccess = false;

    bool terminal() const { return kind == HarbourKind::Terminal; }
    glm::dvec2 along() const { return {sea.y, -sea.x}; }
    glm::dvec2 at(double u, double v) const { return shore + u * along() + v * sea; }
    glm::dvec2 local(glm::dvec2 p) const {
        return {glm::dot(p - shore, along()), glm::dot(p - shore, sea)};
    }
    glm::dvec2 gate() const { return at(0.0, -yardDepth + 3.0); }
    bool covers(glm::dvec2 p, double margin = 0.0) const {
        const glm::dvec2 q = local(p);
        return std::abs(q.x) <= halfWidth + margin && q.y >= -yardDepth - margin && q.y <= 60.0 + margin;
    }
};

std::vector<Harbour> placeHarbours(terrain::Island& land, grid::Bounds bounds, const std::vector<Neighbourhood>& hoods,
                                  const std::vector<Airfield>& airfields, const std::vector<Town>& towns,
                                  const MetroLayout& metro);
void linkHarbours(RoadNet& net, const terrain::Island& land, std::vector<Harbour>& harbours);

}  // namespace town
