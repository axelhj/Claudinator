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
// One main road becomes a highway (highway.cpp: pickHighway) that rises on a viaduct over the
// streets it crosses: there it has no junction, the streets run on beneath.
#pragma once

#include "airfields.hpp"
#include "harbour.hpp"
#include "neighbourhood.hpp"
#include "terrain.hpp"
#include "towns.hpp"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

namespace town {

// Ring, arterials and the highway are main roads; a collector is a neighbourhood's spine;
// streets the rest.
enum class RoadKind : std::uint8_t { Ring, Arterial, Collector, Street, Highway };
inline constexpr double kRingWidth = 13.0, kArterialWidth = 10.0;
// The highway: a 1 m median barrier, 1 m inner shoulders, two 3.5 m lanes and a 3 m outer
// shoulder each way, a 0.5 m barrier at each edge.
inline constexpr double kHighwayWidth = 24.0;
inline constexpr double kHighwayLanes[2] = {3.25, 6.75};  // lane centres off the middle
inline constexpr double kPlazaClear = 75.0;  // m round the town centre with no streets
inline constexpr double kParkingWidth = 8.0;  // m: narrower streets (a village's) have no kerbside parking

struct Road {
    RoadKind kind = RoadKind::Arterial;
    double width = kArterialWidth;  // carriageway
    double sidewalk = 0.0;          // each side
    int hood = -1;                  // the neighbourhood of a street; -1 = main road
    bool deadEnd = false;           // a cul-de-sac (turning circle) at the last point
    std::vector<glm::dvec2> pts;
    // Drawn kLayerLift x this higher: roads of a kind sharing a vertex differ, so where their
    // carriageways overlap at a junction they don't z-fight (each has its own tone).
    int layer = 0;
    int town = 0;  // whose road: a town's index (towns.hpp); -1 = a road between towns
    // A graded main road's surface every kGradeStep along (gradeRoads); empty: it drapes over
    // the ground (roadHeight).
    std::vector<float> grade{};
    std::vector<glm::dvec2> pins{};  // (arc, height over the grade): ends and junctions, ascending
    bool continental = false;  // roads planned beyond the original local network
    bool dirt = false;
    double gradeAt(double s) const;  // s: arc length
    // Half the road corridor: carriageway + sidewalk each side.
    double halfCorridor() const { return width * 0.5 + sidewalk; }
};

// Where the highway rises over streets. Positions are arc lengths along the road (arcLength):
// ramps of kRampLength from each foot (s0, s1) up to a plateau over the streets (`under`).
inline constexpr double kRampLength = 145.0;  // m: 7.4 m up at 6.4 % between vertical curves
inline constexpr double kClearance = 6.0;     // m under the girders at a street
inline constexpr double kDeckDepth = 1.4;     // m from the deck's top to the girders' underside
inline constexpr double kOpenHeight = 4.0;    // m of deck over the ground where the fill ends
inline constexpr double kPierSpacing = 30.0;
inline constexpr double kPierColumns[3] = {-7.0, 0.0, 7.0};  // column offsets across the deck
inline constexpr double kColumnRadius = 0.6;
// The strait's bridge (bridgeStrait): long ramps up to a deck kBridgeClear over the sea under
// its girders, piers kBridgePier apart, none in the kMainSpan between its two pylons, which
// stand kPylonHeight over the deck.
inline constexpr double kBridgeRamp = 700.0, kBridgeClear = 40.0, kBridgePier = 60.0;
inline constexpr double kMainSpan = 560.0, kPylonHeight = 110.0;
struct Viaduct {
    std::size_t road = 0;
    double ramp = kRampLength;  // each ramp's length
    bool bridge = false;        // over the strait: cable-stayed, its main span between the pylons
    bool river = false;         // short span over inland water, with no piers in the channel
    std::vector<double> pylons;
    double s0 = 0.0, s1 = 0.0;  // the ramps' feet
    double h0 = 0.0, h1 = 0.0;  // road heights at the feet (roadHeight)
    double rise = 0.0;          // the plateau above the straight line between them
    // The abutments (road vertices): the ramps are walled fill below kOpenHeight, the deck is
    // open on piers between.
    double a0 = 0.0, a1 = 0.0;
    std::vector<double> piers;      // between the abutments, about kPierSpacing apart
    std::vector<double> junctions;  // where other roads meet the highway (gaps in its median)
    std::vector<double> under;  // where roads pass under (ascending)
    // 0 off the stretch, rising smoothly to 1 on the plateau.
    double ease(double s) const;
    // The deck's top at s, where the road would otherwise be at `ground` (its roadHeight).
    double top(double s, double ground) const;
    bool over(double s) const { return s > s0 && s < s1; }
    // On the plateau: room under it for a road.
    bool clearUnder(double s) const { return s >= s0 + ramp && s <= s1 - ramp; }
};

// A neighbourhood's square, chosen with its streets: open ground with a street on every side,
// and the civic building's lot across the back street, facing it. `front` points from the
// square to its front street (the collector, or a centre's grid row); size: x along the front.
struct SquareSite {
    int hood = -1;
    glm::dvec2 centre{0.0}, front{0.0, 1.0}, size{40.0};
    glm::dvec2 civic{0.0}, civicSize{36.0, 30.0};  // the civic lot's centre and size (same frame)
};

inline constexpr double kLayerLift = 0.0015;  // m; kMaxLayer of them stay under the kinds' 15 mm steps
inline constexpr int kMaxLayer = 7;

struct RoadNet {
    std::vector<Road> roads;  // roads[0] is the ring
    std::vector<Viaduct> viaducts;  // the highway's (none if no main road fits)
    std::vector<SquareSite> squares;  // one per residential and office neighbourhood that has room
    struct Box {
        glm::dvec2 lo{1e18}, hi{-1e18};
        bool empty() const { return lo.x > hi.x; }
    };
    std::vector<Box> towns;  // each town's road bounds (the home town first)
    std::vector<Box> bounds;  // each road's (as roads; empty until buildRoads ends)
    // Whether road i may come within d of p (its bounds grown by d).
    bool near(std::size_t i, glm::dvec2 p, double d) const {
        return i >= bounds.size() || (p.x >= bounds[i].lo.x - d && p.x <= bounds[i].hi.x + d && p.y >= bounds[i].lo.y - d && p.y <= bounds[i].hi.y + d);
    }
    glm::dvec2 lo{0.0}, hi{0.0};  // bounds of every road point
};

// Main roads (not the ring, nor the highway with its viaduct) are graded: level across at the
// highest ground under them, smoothed along (a max filter then a mean, so never under it; at
// most 12 % steep, the low side raised into a ramp), and
// at their ends and every junction pinned to the draped height (roadHeight) the other roads
// there have, blending to it at 8 % at most (less if the next pin is near). Banks fill down to the ground beside them.
inline constexpr double kGradeStep = 4.0;
void gradeRoads(RoadNet& net, const terrain::Island& island);
void addRiverBridges(RoadNet& net, const terrain::Island& island);
// The highest ground within 4 m plus a little: where a road's surface lies.
double roadHeight(const terrain::Island& island, glm::dvec2 p);
// Arc length along r of the point of r nearest to p.
double arcLength(const Road& r, glm::dvec2 p);
// The surface of road `road` (an index; -1 = any at ground) at p: roadHeight, its grade or the deck.
double surfaceHeight(const terrain::Island& island, const RoadNet& net, int road, glm::dvec2 p);

// The roads between `towns` (their routes) join each end to the nearest point of its town's
// streets where the route leaves the town's neighbourhoods.
// Each airfield gets an access road (a country road) from the nearest main road on its apron's
// side to its gate, joining that road at a new vertex.
RoadNet buildRoads(const terrain::Island& island, const std::vector<Neighbourhood>& hoods,
                   const std::vector<Town>& towns = {}, const std::vector<Airfield>& airfields = {},
                   std::vector<Harbour>* harbours = nullptr);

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
// The main road (an arterial) with a run of crossings (streets or other arterials) one viaduct
// can fly over (its ramps' feet clear of the road's ends, junctions, the ring and the other
// crossings, at most 1 km), nearest the town and preferably into it, becomes the highway (kHighwayWidth), with points every 8 m over the
// stretch and its Viaduct (highway.cpp). None if no arterial fits.
void pickHighway(RoadNet& net, const terrain::Island& island);
// Once the network is final: the viaducts' piers (evenly about kPierSpacing apart, each moved
// along till its columns stand clear of the corridors of the roads beneath) and the junctions
// on the highway (highway.cpp).
void finishHighway(RoadNet& net);
// The link over the strait (Town::bridged) split at its bridge's ends; the middle a straight
// highway with points every 8 m on a bridge viaduct (Viaduct::bridge).
void bridgeStrait(RoadNet& net, const terrain::Island& island, const std::vector<Town>& towns);
// Where a main road (not the ring) crosses another road, both get the crossing point as a
// shared vertex, so it is a junction (snapped to a vertex within 3 m); not under a viaduct.
void nodeCrossings(RoadNet& net, bool startsWithRing = true);
// The airfields' access roads (see buildRoads), from a country road or an arterial between
// towns (a highway off its viaducts if none is near), never across the runway.
void linkAirfields(RoadNet& net, const terrain::Island& land, const std::vector<Airfield>& airfields);
// One neighbourhood's streets (streets.cpp); empty if it has no room for any. A residential or
// office neighbourhood (not a suburb) also gets its square, if one fits.
std::vector<Road> buildStreets(const terrain::Island& island, const std::vector<Neighbourhood>& hoods, int hood,
                               std::optional<SquareSite>& square, std::uint64_t layoutSalt = 0);

struct Segment {
    glm::dvec2 a, b;
    double width;
    RoadKind kind;
};
std::vector<Segment> segments(const RoadNet& net);
// Metres from p to the nearest ring road / arterial centreline (streets not counted).
double distanceToMainRoad(const RoadNet& net, glm::dvec2 p);

// Clip the segment in place to an axis-aligned rectangle.
inline bool cropLine(glm::dvec2& a, glm::dvec2& b, glm::dvec2 lo, glm::dvec2 hi) {
    const glm::dvec2 d = b - a;
    double begin = 0.0, end = 1.0;
    for (int axis = 0; axis < 2; ++axis) {
        if (std::abs(d[axis]) < 1e-8) {
            if (a[axis] < lo[axis] || a[axis] >= hi[axis]) return false;
            continue;
        }
        double t0 = (lo[axis] - a[axis]) / d[axis], t1 = (hi[axis] - a[axis]) / d[axis];
        if (t0 > t1) std::swap(t0, t1);
        begin = std::max(begin, t0);
        end = std::min(end, t1);
    }
    if (end - begin < 1e-7) return false;
    b = glm::clamp(a + end * d, lo, hi);
    a = glm::clamp(a + begin * d, lo, hi);
    return true;
}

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
