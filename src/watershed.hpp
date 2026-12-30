#pragma once

#include <glm/glm.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

namespace terrain {

class Island;

struct RiverPoint {
    glm::dvec2 position;
    double surface;
    double halfWidth;
};

enum class Watercourse : std::uint8_t { River, LakeOutlet, Wetland, Stream };

struct RiverReach {
    std::uint64_t id;
    RiverPoint from, to;
    Watercourse kind = Watercourse::River;
};

struct RiverSample {
    std::uint64_t id;
    double surface, signedBankDistance, depth, halfWidth;
    glm::dvec2 direction;
    Watercourse kind=Watercourse::River;
};

class Watershed {
public:
    explicit Watershed(std::vector<RiverReach> reaches = {});
    std::span<const RiverReach> reaches() const { return reaches_; }
    std::span<const std::size_t> reachesNear(glm::dvec2 point) const;
    std::optional<RiverSample> sample(glm::dvec2 point) const;
    glm::dvec2 bankOffset(std::size_t reach, double t) const;
    static double channelDepth(Watercourse kind, double width, double signedBankDistance);
    double shapeGround(glm::dvec2 point, double original) const;
    double valleyGrade(glm::dvec2 point, double original, double inland) const;
    void clearBasins();
    void protectBasin(glm::dvec2 centre, double radius);
    void retainBasins(const Watershed& old);

    static constexpr double kLookupPitch = 256.0;
    static constexpr double kMaxBankReach = 192.0;

private:
    std::vector<RiverReach> reaches_;
    std::vector<std::array<glm::dvec2, 2>> banks_;
    glm::dvec2 lo_{0.0}, hi_{0.0};
    struct Bucket {
        std::vector<std::size_t> reaches;
        float valley = 0.f;
    };
    std::unordered_map<std::uint64_t, Bucket> index_;
    void indexValley(glm::dvec2 a, glm::dvec2 b, double width);
};

Watershed buildWatershed(const Island& land);
Watershed addInlandWater(const Island& land);

}                      
