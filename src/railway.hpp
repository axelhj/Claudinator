// The railway (pure, doubles, metres): a double-track high-speed loop round the mainland.
// - Waypoints: on kRailAngles rays from the mainland's centre, the first point on dry, gentle
//   ground, clear of neighbourhoods and airfields, kRailInland (or further: hilly coast) in
//   from the coast; and a station site beside each mainland town and city and the home town
//   (just outside its neighbourhoods towards the coast, if within kRailDetour of the loop,
//   twice that for the home town), and beside each mainland village it passes within
//   kRailVillage of (kRailApart from other stations),
//   which takes the place of the waypoints near its bearing.
// - Between waypoints the line is routed over the land (route.hpp, neighbourhoods and
//   airfields avoided), then resampled every kRailStep and smoothed (broad curves).
// - Graded: the ground eased along, held to kRailGrade both ways (cut and fill), then raised
//   kRailClear over every road it crosses and over the sea, and levelled through each
//   station's platforms. The island's ground is carved into cuttings (railCut,
//   terrain_cut.hpp); deeper than kRailDeepest it is a tunnel; a bridge where it stands
//   kRailBridge over the ground, over water and over roads; a bank (gen/railway) elsewhere it
//   is above the ground.
// - Stations: kPlatform-long platforms outside both tracks, the station building on the side
//   facing the town (gen/railway; the trains: trains.hpp).
#pragma once

#include "airfields.hpp"
#include "grid.hpp"
#include "neighbourhood.hpp"
#include "roads.hpp"
#include "terrain.hpp"
#include "towns.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <unordered_map>
#include <vector>

namespace town {

inline constexpr int kRailAngles = 40;
inline constexpr double kRailInland = 1500.0, kRailDetour = 5000.0;
inline constexpr double kRailStep = 20.0;    // m between the line's points
inline constexpr double kRailTrack = 2.25;   // m from the line to each track's centre
inline constexpr double kRailHalf = 6.5;     // half the formation (the bank's top, the deck)
inline constexpr double kRailBank = 1.2;     // m of bank at least
inline constexpr double kRailGrade = 0.035;  // steepest
inline constexpr double kRailRouteSlope = 0.06;  // routed (route.hpp) between nodes
inline constexpr double kRailClear = 7.5;    // m from a road's surface to the sleepers over it
inline constexpr double kRailBridge = 12.0;  // m over the ground: a bridge
inline constexpr double kRailDeepest = 22.0; // m under the ground at most in a cutting; deeper: a tunnel
inline constexpr double kRailFloor = 0.8;    // m from the sleepers' top down to the formation
inline constexpr float kPlatformUp = 0.76f;  // m over the sleepers
inline constexpr double kPlatformIn = kRailTrack + 1.65, kPlatformOut = kRailTrack + 6.0;
inline constexpr double kPlatform = 220.0;   // m long
inline constexpr double kRailVillage = 1500.0, kRailApart = 4000.0;  // a village's station

struct RailStation {
    double s = 0.0;  // arc along the line of its middle
    int town = 0;    // the town it serves
    int side = 1;    // the building's side: +1 on normal()'s side (right of the line's direction), -1 left
};

struct RailPlatform {
    glm::dvec3 machine;      // machine's base
    glm::dvec3 arrival;      // feet in front of the machine
    glm::dvec2 right;        // toward this platform from the tracks
};

struct Railway {
    std::vector<glm::dvec2> pts;       // a closed loop; the last point joins the first
    std::vector<float> height;         // the sleepers' top at each point
    std::vector<float> ground;         // the ground under each point
    std::vector<std::uint8_t> bridge;  // from this point to the next on a bridge: 1, over a road: 2 (no pier)
    std::vector<std::uint8_t> tunnel;  // 1: this point is in a tunnel
    std::vector<RailStation> stations; // by arc
    double step = kRailStep;           // m between points (the loop's length / their count)
    std::unordered_map<std::uint64_t, std::vector<std::uint32_t>> index;  // segments by cell

    bool empty() const { return pts.size() < 3; }
    double length() const { return step * double(pts.size()); }
    std::size_t next(std::size_t i) const { return i + 1 == pts.size() ? 0 : i + 1; }
    double wrap(double s) const;                 // into [0, length)
    glm::dvec2 at(double s) const;               // the line's centre at arc s
    glm::dvec2 dir(double s) const;              // unit, along
    glm::dvec2 normalAt(std::size_t i) const;    // right, mitred: across the chord through i's neighbours
    glm::dvec2 normal(double s) const;           // right of the line's direction (x-z, y up), between the points' mitred normals
    glm::dvec2 track(double s, int side) const { return at(s) + normal(s) * (side * kRailTrack); }  // side ±1: right / left track
    RailPlatform platform(const RailStation& station, int side) const;
    int mainStation(const std::vector<Town>& towns) const;
    double heightAt(double s) const;             // the sleepers' top
    bool bridgeAt(double s) const { return !empty() && bridge[std::size_t(wrap(s) / step)] != 0; }
    // The segments (i: pts[i] -> pts[next(i)]) passing within kRailIndexReach of a cell.
    const std::vector<std::uint32_t>& segmentsIn(grid::CellCoord c) const;
    // m from p to the line's centre (more than `within`: further, not measured).
    double distance(glm::dvec2 p, double within = 60.0) const;
    // The arc of the line's point nearest p; -1 if none within `within`.
    double arcNear(glm::dvec2 p, double within = 60.0) const;
};
inline constexpr double kRailIndexReach = 64.0;

// The cuttings it needs, for Island::carve (the formation kRailFloor under the sleepers).
terrain::Cut railCut(const Railway& rail);

Railway buildRailway(const terrain::Island& island, const std::vector<Neighbourhood>& hoods,
                     const std::vector<Town>& towns, const std::vector<Airfield>& airfields,
                     const RoadNet& roads);

}  // namespace town
