// Road network (pure, doubles, metres). Each neighbourhood gets a rectangular street grid in its
// own frame (StreetGrid), clipped to its region and kept to its largest connected piece. A ring
// road arcs round downtown from beach to beach; spokes join it to the downtown grid. Arterials
// (two straight segments each, along a minimum spanning tree of the neighbourhood centres) join
// the grids to each other, ending on grid nodes or ring vertices, so everything is connected.
#pragma once

#include "neighbourhood.hpp"
#include "terrain.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace town {

enum class RoadKind : std::uint8_t { Ring, Arterial, Street };
inline constexpr double kRingWidth = 13.0, kArterialWidth = 10.0;
inline constexpr double kRingRadius = kDowntownReach + 45.0;
inline constexpr double kPlazaClear = 75.0;  // m round the town centre with no street nodes

// Nodes at at(i, j) for i, j in [-n, n]; streets run from a node to (i + 1, j) ("u" streets)
// and to (i, j + 1) ("v" streets).
struct StreetGrid {
    enum : std::uint8_t { kNode = 1, kStreetU = 2, kStreetV = 4 };
    int hood = 0;
    glm::dvec2 origin{0.0}, u{1.0, 0.0}, v{0.0, 1.0}, pitch{100.0};
    double width = 10.0, sidewalk = 2.0;  // carriageway, each sidewalk
    int n = 0;
    std::vector<std::uint8_t> bits;  // (2n + 1)² nodes

    bool inside(int i, int j) const { return i >= -n && i <= n && j >= -n && j <= n; }
    std::uint8_t at(int i, int j) const {
        return inside(i, j) ? bits[std::size_t((j + n) * (2 * n + 1) + (i + n))] : 0;
    }
    bool node(int i, int j) const { return at(i, j) & kNode; }
    bool streetU(int i, int j) const { return at(i, j) & kStreetU; }
    bool streetV(int i, int j) const { return at(i, j) & kStreetV; }
    glm::dvec2 pos(double i, double j) const { return origin + i * pitch.x * u + j * pitch.y * v; }
    // World position -> fractional grid coordinates (inverse of pos).
    glm::dvec2 local(glm::dvec2 p) const {
        return {glm::dot(p - origin, u) / pitch.x, glm::dot(p - origin, v) / pitch.y};
    }
    // Half the road corridor: carriageway + sidewalk each side.
    double halfCorridor() const { return width * 0.5 + sidewalk; }
};

// A polyline of straight segments (ring road, arterials, spokes).
struct Road {
    RoadKind kind = RoadKind::Arterial;
    double width = kArterialWidth;
    std::vector<glm::dvec2> pts;
};

struct RoadNet {
    std::vector<StreetGrid> grids;  // one per neighbourhood that has streets
    std::vector<Road> roads;        // roads[0] is the ring
};

RoadNet buildRoads(const terrain::Island& island, const std::vector<Neighbourhood>& hoods);

// Every road as segments (streets too), for maps and tests.
struct Segment {
    glm::dvec2 a, b;
    double width;
    RoadKind kind;
};
std::vector<Segment> segments(const RoadNet& net);
// Metres from p to the nearest ring road / arterial centreline (streets not counted).
double distanceToMainRoad(const RoadNet& net, glm::dvec2 p);

}  // namespace town
