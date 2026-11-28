// Island terrain maps (pure, doubles, metres; sea level = 0).
// The island is a noisy disc whose coast is where the signed shore distance crosses zero. Land
// is a blend of landscapes (coastal plain, rolling hills, mountains with a ridge and terraced
// cliffs), weighted by soft Voronoi distances to a few seeded sites, so they join without
// seams. The town centre stays at the world origin (grid::kTownCentre): the island is placed
// so that a stretch of coast lies kBeachInland metres from it along a seeded direction, and a
// plain site sits on the origin, which gives a wide gentle beach in front of downtown.
// Where mountains or hills reach the sea, the shore ramp is short and steep (rocky coast).
#pragma once

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <vector>

namespace terrain {

enum class Landscape : std::uint8_t { Plain, Hills, Mountains };
inline constexpr int kLandscapes = 3;

inline constexpr double kIslandRadius = 3500.0;  // mean, before coast noise
inline constexpr double kBeachInland = 600.0;    // town centre to the waterline
inline constexpr double kSeaDepth = 80.0;        // sea floor far from the shore
// The plaza round the town centre is levelled to the centre's height out to kPadRadius, then
// blends back into the terrain over kPadBlend (the test scene and showcase stand on it).
inline constexpr double kPadRadius = 70.0, kPadBlend = 40.0;

struct Sample {
    double height = 0.0;  // m above sea level; < 0 is sea
    double shore = 0.0;   // ~ signed metres to the coastline, > 0 on land
    std::array<double, kLandscapes> weight{};  // sum to 1
};

class Island {
public:
    explicit Island(std::uint64_t seed);

    Sample sample(glm::dvec2 xz) const;
    double height(glm::dvec2 xz) const { return sample(xz).height; }
    double shore(glm::dvec2 xz) const;
    // The walkable ground: height() with the plaza levelled to plazaHeight().
    double ground(glm::dvec2 xz) const;
    double plazaHeight() const { return plaza_; }

    std::uint64_t seed() const { return seed_; }
    glm::dvec2 centre() const { return centre_; }
    glm::dvec2 beachDir() const { return beachDir_; }  // unit, town centre -> sea
    glm::dvec2 ridgeA() const { return ridgeA_; }
    glm::dvec2 ridgeB() const { return ridgeB_; }

private:
    struct Site {
        glm::dvec2 pos;
        Landscape type;
    };
    std::array<double, kLandscapes> weights(glm::dvec2 xz) const;
    double landHeight(Landscape type, glm::dvec2 xz) const;

    std::uint64_t seed_;
    glm::dvec2 centre_{0.0}, beachDir_{1.0, 0.0};
    glm::dvec2 ridgeA_{0.0}, ridgeB_{0.0};  // mountain ridge crest line
    std::array<Site, 4> sites_{};
    double plaza_ = 0.0;
};

// Top-down RGB map of the whole world (size × size, row 0 = -z, column 0 = -x): sea by depth,
// sand, landscapes by colour, rock on steep ground, hill shading, 50 m contours, and the
// town centre as a red dot.
std::vector<std::uint8_t> debugMap(const Island& island, int size, bool centre = true);  // centre: mark the town centre

}  // namespace terrain
