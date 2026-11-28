// Road network (pure, doubles, metres). Every road is a polyline of straight segments.
// Streets (streets.cpp): downtown gets an irregular grid (row and column pitch vary, nodes
// jittered a little); the other neighbourhoods grow theirs: a curving collector through the
// centre, branches off it that wander and end in a cul-de-sac or join another street, and a
// few branches off those. Junctions are shared vertices (a joining street's end point is also
// inserted into the street it meets), so the network is a graph on exact points.
// A ring road arcs round downtown from beach to beach, its radius wandering with noise
// (kRingMinRadius..kRingMaxRadius, ringRadius). Street ends near it run on to it and meet it on
// a shared ring vertex; spokes join it to downtown only where no street does.
// Arterials (two straight segments each, along a minimum spanning tree of the neighbourhood
// centres) join the neighbourhoods' streets to each other, so everything is connected.
#pragma once

#include "neighbourhood.hpp"
#include "terrain.hpp"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

namespace town {

// Ring and arterials are main roads; a collector is a neighbourhood's spine; streets the rest.
enum class RoadKind : std::uint8_t { Ring, Arterial, Collector, Street };
inline constexpr double kRingWidth = 13.0, kArterialWidth = 10.0;
inline constexpr double kPlazaClear = 75.0;  // m round the town centre with no streets

struct Road {
    RoadKind kind = RoadKind::Arterial;
    double width = kArterialWidth;  // carriageway
    double sidewalk = 0.0;          // each side
    int hood = -1;                  // the neighbourhood of a street; -1 = main road
    bool deadEnd = false;           // a cul-de-sac (turning circle) at the last point
    std::vector<glm::dvec2> pts;
    // Half the road corridor: carriageway + sidewalk each side.
    double halfCorridor() const { return width * 0.5 + sidewalk; }
};

struct RoadNet {
    std::vector<Road> roads;  // roads[0] is the ring
};

RoadNet buildRoads(const terrain::Island& island, const std::vector<Neighbourhood>& hoods);

// Building blocks of buildRoads (road_links.cpp); `verts` are each neighbourhood's street points.
// Downtown street ends at or past the ring, heading out, carry on (an arterial) to the nearest
// street point of another neighbourhood ahead (within 450 m and 35°; two per neighbourhood).
void linkDowntown(RoadNet& net, const terrain::Island& island, const std::vector<Neighbourhood>& hoods,
                  const std::vector<std::vector<glm::dvec2>>& verts);
// Every neighbourhood (not a suburb) within kRingArterialReach of the town centre and not yet
// `linked` to the ring gets its own arterial from the ring's nearest point.
inline constexpr double kRingArterialReach = 1500.0;
void ringArterials(RoadNet& net, const terrain::Island& island, const std::vector<Neighbourhood>& hoods,
                   const std::vector<std::vector<glm::dvec2>>& verts, const std::vector<bool>& linked);
// Where a main road (not the ring) crosses another road, both get the crossing point as a
// shared vertex, so it is a junction (snapped to a vertex within 3 m).
void nodeCrossings(RoadNet& net);
// One neighbourhood's streets (streets.cpp); empty if it has no room for any.
std::vector<Road> buildStreets(const terrain::Island& island,
                               const std::vector<Neighbourhood>& hoods, int hood);

struct Segment {
    glm::dvec2 a, b;
    double width;
    RoadKind kind;
};
std::vector<Segment> segments(const RoadNet& net);
// Metres from p to the nearest ring road / arterial centreline (streets not counted).
double distanceToMainRoad(const RoadNet& net, glm::dvec2 p);

// Where p-q crosses a-b: (t along p-q, u along a-b), both in [0, 1]; none if parallel or apart.
inline std::optional<glm::dvec2> segmentCross(glm::dvec2 p, glm::dvec2 q, glm::dvec2 a, glm::dvec2 b) {
    const glm::dvec2 r = q - p, s = b - a;
    const double den = r.x * s.y - r.y * s.x;
    if (std::abs(den) < 1e-9) return std::nullopt;
    const glm::dvec2 ap = a - p;
    const double t = (ap.x * s.y - ap.y * s.x) / den, u = (ap.x * r.y - ap.y * r.x) / den;
    if (t < 0.0 || t > 1.0 || u < 0.0 || u > 1.0) return std::nullopt;
    return glm::dvec2(t, u);
}

// Point of segment a-b nearest to p.
inline glm::dvec2 closestOnSegment(glm::dvec2 p, glm::dvec2 a, glm::dvec2 b) {
    const glm::dvec2 ab = b - a;
    const double t = std::clamp(glm::dot(p - a, ab) / std::max(glm::dot(ab, ab), 1e-12), 0.0, 1.0);
    return a + ab * t;
}
inline double segmentDistance(glm::dvec2 p, glm::dvec2 a, glm::dvec2 b) {
    return glm::length(p - closestOnSegment(p, a, b));
}

}  // namespace town
