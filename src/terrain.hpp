// Island terrain maps (pure, doubles, metres; sea level = 0).
// The town's island is a noisy disc whose coast is where the signed shore distance crosses
// zero. Land is a blend of landscapes (coastal plain, rolling hills, mountains with a ridge and
// terraced cliffs), weighted by soft Voronoi distances to a few seeded sites, so they join
// without seams. The town centre stays at the world origin (grid::kTownCentre): the island is
// placed so that a stretch of coast lies kBeachInland metres from it along a seeded direction,
// and a plain site sits on the origin, which gives a wide gentle beach in front of downtown.
// Where mountains or hills reach the sea, the shore ramp is short and steep (rocky coast).
// Behind it lies the mainland (kMainlandRadius, ten times as wide): the same landscapes from
// sites on a kSitePitch grid, its ranges longer and higher; its coast runs kMainlandOverlap
// inside the town island's back coast, calm near the town (no big bays reach it), and the two
// fuse by a smooth maximum of shore and height, so the town's island keeps its own ground.
// Across a strait (about kStrait wide) off the mainland's side lies a second island
// (kFarIslandRadius), its landscapes from the same site grid.
#pragma once

#include "terrain_cut.hpp"
#include "terrain_massif.hpp"
#include "terrain_relief.hpp"
#include "watershed.hpp"
#include "grid.hpp"
#include "lakes.hpp"

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <limits>
#include <vector>

namespace terrain {

enum class Landscape : std::uint8_t { Plain, Hills, Mountains };
inline constexpr int kLandscapes = 3;

inline constexpr double kIslandRadius = 3500.0;  // the town's island: mean, before coast noise
inline constexpr double kMainlandRadius = 30000.0;
inline constexpr double kMainlandOverlap = 1200.0;  // m the mainland's coast runs inside the island's
inline constexpr double kSitePitch = 6000.0;        // mainland landscape sites
inline constexpr double kFarIslandRadius = 9000.0;  // the second island
inline constexpr double kStrait = 2200.0;           // its strait, where its axis meets the mainland
inline constexpr double kBeachInland = 600.0;    // town centre to the waterline
// The plain's rounded hills: up to kPlainHills m, faded in from kPlainHillsFrom m from the town.
inline constexpr double kPlainHills = 38.0, kPlainHillsFrom = 2500.0;
// The rendered swell can reach 0.68 m. Keep dry ground above it outside the wet fringe.
inline constexpr double kCoastalClearance = 0.8, kWetFringe = 0.30;
inline constexpr double kSeaDepth = 80.0;        // sea floor far from the shore
// The plaza round the town centre is levelled to the centre's height out to kPadRadius, then
// blends back into the terrain over kPadBlend.
inline constexpr double kPadRadius = 70.0, kPadBlend = 40.0;

// A levelled oriented rectangle (an airfield's, town/airfields.hpp): ground() is `height` on it,
// blending back into the terrain over `blend` round it.
struct Pad {
    glm::dvec2 centre{0.0}, axis{1.0, 0.0};  // axis: unit, along half.x
    glm::dvec2 half{0.0};
    double height = 0.0, blend = 80.0;
};

struct Sample {
    double height = 0.0;  // m above sea level; < 0 is sea
    double shore = 0.0;   // ~ signed metres to the coastline, > 0 on land
    std::array<double, kLandscapes> weight{};  // sum to 1
};

class Island {
public:
    explicit Island(std::uint64_t seed, grid::Bounds bounds = {}, double mainlandRadius = kMainlandRadius);

    Sample sample(glm::dvec2 xz) const;
    double height(glm::dvec2 xz) const { return sample(xz).height; }
    double shore(glm::dvec2 xz) const;
    double homeShore(glm::dvec2 xz) const;  // the town's island alone
    double mainShore(glm::dvec2 xz) const;  // the mainland alone
    double farShore(glm::dvec2 xz) const;   // the second island alone
    // The walkable ground: height() with a raised coast, levelled plaza and pads, and railway cuttings.
    double ground(glm::dvec2 xz) const;
    using GroundProfile = double (*)(std::uint64_t, glm::dvec2);
    void setGroundProfile(GroundProfile profile) { groundProfile_ = profile; }
    void extendMainland() { connectedWorld_ = true; }
    void level(const Pad& pad) { pads_.push_back(pad); }  // before anything reads ground()
    void carve(Cut cut) { cut_ = std::move(cut); }        // the railway's cuttings (terrain_cut.hpp)
    void setReliefMask(ReliefMask mask) { reliefMask_ = std::move(mask); }
    double reliefWeight(glm::dvec2 p) const { return reliefMask_.weight(p); }
    const Massif& massif() const { return massif_; }
    void placeMassif();
    const Watershed& watershed() const { return watershed_; }
    bool nearRiver(glm::dvec2 p, double buffer = 0.0) const {
        const auto water = watershed_.sample(p);
        return water && water->signedBankDistance < buffer;
    }
    void setWatershed(Watershed water) { watershed_ = std::move(water); }
    const std::optional<town::Lake>& inlandLake() const { return lake_; }
    void setLake(std::optional<town::Lake> lake) { lake_ = std::move(lake); }
    double lakeDepth(glm::dvec2 p) const { return lake_ ? lake_->depth(p) : 0.0; }
    std::optional<double> inlandWaterLevel(glm::dvec2 p) const {
        if (lake_ && lake_->depth(p) > 0.0) return lake_->surface;
        const auto water = watershed_.sample(p);
        if (water && water->signedBankDistance < 0.0) return water->surface;
        return std::nullopt;
    }
    bool reservesWater(glm::dvec2 p, double riverBuffer = 0.0) const {
        return nearRiver(p, riverBuffer) || lakeDepth(p) > 0.0;
    }
    double plazaHeight() const { return plaza_; }

    std::uint64_t seed() const { return seed_; }
    glm::dvec2 centre() const { return centre_; }
    glm::dvec2 beachDir() const { return beachDir_; }  // unit, town centre -> sea
    glm::dvec2 ridgeA() const { return sites_[3].a; }
    glm::dvec2 ridgeB() const { return sites_[3].b; }
    double mainlandRadius() const { return mainlandRadius_; }
    glm::dvec2 mainCentre() const { return mainCentre_; }
    glm::dvec2 farCentre() const { return farCentre_; }
    // Where the second island's axis crosses the strait: the mainland's coast and the island's.
    glm::dvec2 straitMain() const { return straitMain_; }
    glm::dvec2 straitFar() const { return straitFar_; }

private:
    struct Site {
        glm::dvec2 pos{0.0};
        Landscape type = Landscape::Plain;
        glm::dvec2 a{0.0}, b{0.0};  // mountains: the ridge crest line
        double width = 1100.0;      // ... the crest's falloff, m
        double scale = 1.0;         // ... and its height
    };
    struct Weighted {
        std::array<const Site*, 9> site{};
        std::array<double, 9> w{};
        int n = 0;
    };
    // What both landmasses look up at one point, worked out once: the 500 m warp, the plain's
    // and the hills' heights (NaN until needed).
    struct Shared {
        glm::dvec2 xz{0.0};
        double relief = -1.0;
        bool warped = false;
        glm::dvec2 warp{0.0};
        double plain = std::numeric_limits<double>::quiet_NaN(), hills = std::numeric_limits<double>::quiet_NaN();
    };
    glm::dvec2 warp(Shared& s) const;
    // The sites near the (warped) point and their weights (summing to 1).
    Weighted homeWeights(Shared& s) const;
    Weighted mainWeights(Shared& s) const;
    void placeFarIsland(glm::dvec2 half);
    double landHeight(const Site& site, Shared& s) const;
    // One landmass's sample; its shore ramp at least minWidth wide.
    Sample part(const Weighted& w, double shore, Shared& s, double minWidth) const;

    double outerShore(glm::dvec2 at) const;
    std::uint64_t seed_;
    GroundProfile groundProfile_ = nullptr;
    bool connectedWorld_ = false;
    double mainlandRadius_;
    glm::dvec2 centre_{0.0}, beachDir_{1.0, 0.0};
    std::array<Site, 4> sites_{};  // the town's island; [3] its mountains
    glm::dvec2 mainCentre_{0.0}, farCentre_{0.0}, straitMain_{0.0}, straitFar_{0.0};
    glm::ivec2 siteLo_{0};  // the mainland's site grid: cells siteLo_ + [0, siteN_)
    int siteN_ = 0;
    std::vector<Site> mainSites_;
    double plaza_ = 0.0;
    std::vector<Pad> pads_;
    Massif massif_;
    Watershed watershed_;
    std::optional<town::Lake> lake_;
    ReliefMask reliefMask_;
    Cut cut_;
};

// Top-down RGB map of the square [-half, half)² round the origin (size × size, row 0 = -z,
// column 0 = -x; half 0 = the whole world): sea by depth, sand, landscapes by colour, rock on
// steep ground, hill shading, 50 m contours, and the town centre as a red dot.
std::vector<std::uint8_t> debugMap(const Island& island, int size, bool centre = true, double half = 0.0,
                                   glm::dvec2 origin = glm::dvec2(0));  // centre: mark the town centre

}  // namespace terrain
