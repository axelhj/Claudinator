// Seeded airfields on levelled terrain, in metres. Major and local routes guide
// placement; each runway has an apron facing the nearest safe road and separate access.
#pragma once

#include "neighbourhood.hpp"
#include "terrain.hpp"
#include "towns.hpp"

#include <glm/glm.hpp>

#include <cmath>
#include <vector>

namespace town {

// The apron: u (along the runway) within ±kApronHalf, v (across, from the runway's centre
// line) from its edge out kApronDepth. The access road comes in at u = kGateU.
inline constexpr double kApronHalf = 120.0, kApronDepth = 130.0, kGateU = 70.0;
// The pad reaches kPadEnd past each runway end, kPadSide past its far edge, kPadBack behind the apron.
inline constexpr double kPadEnd = 60.0, kPadSide = 25.0, kPadBack = 15.0;
inline constexpr double kStripLength = 1200.0, kStripWidth = 30.0;  // the airstrip's runway
inline constexpr double kBaseLength = 2400.0, kBaseWidth = 45.0;    // the air force base's
inline constexpr double kStripFrom = 4000.0, kStripTo = 12000.0;    // m from the town centre
inline constexpr int kMilitaryBases = 3, kExtraCivilianStrips = 8;
inline constexpr double kBaseFrom = 3000.0, kBaseTo = 9000.0;       // m from the big city's centre
inline constexpr double kNearFrom = 2500.0, kNearTo = 8000.0;       // another town's strip, from it
inline constexpr unsigned kCityStrip = 60, kTownStrip = 30;         // % of cities, towns with one

struct Airfield {
    glm::dvec2 centre{0.0};          // the runway's middle
    glm::dvec2 along{1.0, 0.0};      // unit, along the runway
    glm::dvec2 side{0.0, 1.0};       // unit, across it towards the apron
    double length = kStripLength, width = kStripWidth;
    double height = 0.0;             // the levelled pad's
    bool military = false;
    bool businessJet = false;
    int town = 0;                    // the town it serves (towns.hpp: 0 the home town)

    glm::dvec2 at(double u, double v) const { return centre + along * u + side * v; }
    glm::dvec2 local(glm::dvec2 p) const { return {glm::dot(p - centre, along), glm::dot(p - centre, side)}; }
    double apronFrom() const { return width * 0.5; }
    double apronTo() const { return width * 0.5 + kApronDepth; }
    glm::dvec2 gate() const { return at(kGateU, apronTo() - 6.0); }  // the access road's end
    terrain::Pad pad() const;
    // On the pad (grown by margin).
    bool covers(glm::dvec2 p, double margin = 0.0) const;
    // On the runway or the apron (grown by margin): no grass.
    bool paved(glm::dvec2 p, double margin = 0.0) const {
        const glm::dvec2 q = local(p);
        return (std::abs(q.x) <= length * 0.5 + margin && std::abs(q.y) <= width * 0.5 + margin) ||
               (std::abs(q.x) <= kApronHalf + margin && q.y >= apronFrom() - margin && q.y <= apronTo() + margin);
    }
};

// Places them (the home town's airstrip first, then the base, then the others; any may be
// missing where no site fits) and levels
// their pads into the island.
std::vector<Airfield> placeAirfields(terrain::Island& island, const std::vector<Neighbourhood>& hoods,
                                     const std::vector<Town>& towns);
std::vector<Airfield> placeContinentalAirfields(terrain::Island& island, grid::Bounds bounds);

}  // namespace town
