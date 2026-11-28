// Neighbourhoods (pure, doubles, metres). Downtown sits on the town centre; the others are
// seeded on dry, gentle land at least kHoodSpacing apart (kDowntownSpacing from downtown). Each has a zone (its building mix), a
// street-grid frame turned in 15° steps, a reach (noisy radius) and a building density.
// A point belongs to the nearest neighbourhood whose reach covers it (else to the countryside).
// Greenbelts are the strips along every region border, the beach and steep ground: nothing is
// built there (stage 7 plants forest on them).
// Suburbs: after the others, smaller residential neighbourhoods are seeded in a band just past
// downtown's reach, round the ring's arc (kSuburbOut out, kSuburbSpacing apart). They take only
// land the others leave as countryside, so they change no other region (nor the ring).
// Small centres: the kCentres largest residential and office neighbourhoods (by buildable land
// round their centre) get a small city centre, kCentreReach round it: a loose grid of short
// streets (streets.cpp) whose plots are downtown's (plots.cpp), built low (lofts, offices) on
// paving. zoneAt and cityAt count them as downtown.
#pragma once

#include "grid.hpp"
#include "terrain.hpp"

#include <glm/glm.hpp>

#include <cmath>
#include <vector>

namespace town {

inline constexpr double kHoodSpacing = 600.0;  // m between neighbourhood centres, at least
inline constexpr double kDowntownSpacing = 820.0;  // m from downtown's centre (room for the ring)
inline constexpr double kGreenbelt = 22.0;     // m each side of a region border
inline constexpr double kMaxBuildSlope = 0.14;  // rise per metre; steeper is greenbelt
inline constexpr double kBeachBelt = 60.0;     // m inland from the waterline kept green
inline constexpr double kDowntownReach = 380.0;  // nominal; the real reach follows the ring
inline constexpr double kRingMinRadius = 330.0, kRingMaxRadius = 650.0;
inline constexpr double kRingArc0 = 45.0, kRingArc1 = 315.0;  // degrees from the beach direction
inline constexpr double kPastRing = 100.0;  // m downtown reaches beyond the ring road
inline constexpr double kRingClear = 80.0;  // m, at least, from the ring to another hood's border
inline constexpr double kSuburbOut = 190.0;      // m past downtown's reach to a suburb's centre
inline constexpr double kSuburbReach = 250.0;    // a suburb's mean radius
inline constexpr double kSuburbSpacing = 380.0;  // m between suburb centres, at least
inline constexpr int kCentres = 3;
inline constexpr double kCentreReach = 135.0;  // m: a small centre's grid nodes stay inside
inline constexpr double kCentreFringe = 35.0;  // m past it: the plots along its outer streets
inline constexpr double kCentreStreet = 11.0;  // m wide, its grid's streets (3 m sidewalks)

struct Neighbourhood {
    glm::dvec2 centre{0.0};
    grid::Zone zone = grid::Zone::Residential;  // never Rural
    double angle = 0.0;   // street-grid frame, radians, a multiple of 15°
    double reach = 400.0;  // mean radius; the border wobbles round it
    float density = 0.85f;  // chance a plot is built
    bool suburb = false;    // Residential: villas round downtown (placed last)
    double centreReach = 0.0;  // > 0: a small centre this far round `centre`
    int town = 0;              // its town (towns.hpp); 0 = the home town
    bool village = false;      // a village's: narrow streets, no kerbside parking
    bool dense = false;        // Residential: narrow streets, narrow lots, houses on the pavement
    bool inCentre(glm::dvec2 p, double fringe = 0.0) const {
        return centreReach > 0.0 && glm::length(p - centre) < centreReach + fringe;
    }
    glm::dvec2 u() const { return {std::cos(angle), std::sin(angle)}; }
    glm::dvec2 v() const { return {-std::sin(angle), std::cos(angle)}; }
};

// The ring road's radius (round grid::kTownCentre) at `deg` degrees from the beach direction,
// in [kRingArc0, kRingArc1] (callers clamp to it on the open beach side): wanders with 1D noise
// between the min and max radius, and bends in where another neighbourhood is near, staying
// kRingClear inside downtown's border with it so both sides of the ring are downtown.
double ringRadius(const terrain::Island& island, const std::vector<Neighbourhood>& hoods,
                  double deg);
// Degrees of p from the beach direction round the town centre, in [0, 360).
double ringDegrees(const terrain::Island& island, glm::dvec2 p);

// Downtown first (index 0, on grid::kTownCentre), then the others in seeded order.
std::vector<Neighbourhood> placeNeighbourhoods(const terrain::Island& island);

struct Region {
    int hood = -1;         // index into the neighbourhoods; -1 = countryside
    double edge = 0.0;     // m inside the region's border (neighbours, reach, beach)
    bool green = false;    // greenbelt: border strip, beach or steep; never built on
};

// Cheap: nearest neighbourhood, border distance and the beach (no slope).
Region hoodAt(const terrain::Island& island, const std::vector<Neighbourhood>& hoods,
              glm::dvec2 p);
// Also marks steep ground green (samples the height three times).
Region regionAt(const terrain::Island& island, const std::vector<Neighbourhood>& hoods,
                glm::dvec2 p);
double slopeAt(const terrain::Island& island, glm::dvec2 p);
// Built like downtown: downtown's land, or a small centre's (with its fringe).
inline bool cityAt(const std::vector<Neighbourhood>& hoods, const Region& r, glm::dvec2 p) {
    if (r.hood < 0 || r.green) return false;
    const Neighbourhood& h = hoods[std::size_t(r.hood)];
    return h.zone == grid::Zone::Downtown || h.inCentre(p, kCentreFringe);
}

}  // namespace town
