#include "plan.hpp"

#include "rng.hpp"
#include "showcase_land.hpp"

namespace town {
namespace {

class DefaultCityPlan final : public CityPlan {
public:
    float density(District, grid::Zone, float base) const override { return base; }
    BuildingWeights buildings(District, grid::Zone, BuildingWeights base) const override { return base; }
    float adjacency(District a, District b) const override {
        if (a == b) return 1.0f;
        const auto pair = [=](District x, District y) {
            return (a == x && b == y) || (a == y && b == x);
        };
        if (pair(District::Rural, District::Downtown) || pair(District::Farmstead, District::Downtown)) return 0.0f;
        if (pair(District::Industrial, District::Upscale) ||
            pair(District::Rural, District::Midtown)) return 0.08f;
        return 0.75f;
    }
};

class ShowcaseCityPlan final : public CityPlan {
public:
    explicit ShowcaseCityPlan(Showcase showcase) : showcase_(showcase) {}
    float density(District, grid::Zone, float) const override {
        return showcase_ == Showcase::Dirt ? 0.5f : 1.0f;
    }
    BuildingWeights buildings(District, grid::Zone, BuildingWeights) const override {
        using gen::BuildingType;
        BuildingWeights weights{};
        if (showcase_ == Showcase::Dirt) weights.fill(1.0f);
        if (showcase_ == Showcase::Farms) {
            weights[std::size_t(BuildingType::Barn)] = 1.0f;
            weights[std::size_t(BuildingType::Victorian)] = 1.0f;
        }
        if (showcase_ == Showcase::Industry) {
            weights[std::size_t(BuildingType::Warehouse)] = 1.0f;
            weights[std::size_t(BuildingType::Loft)] = 1.0f;
        }
        return weights;
    }
    float adjacency(District a, District b) const override { return defaultCityPlan().adjacency(a, b); }

private:
    Showcase showcase_;
};

}  // namespace

Plan::Plan(const RegionFrame& frame, Showcase showcase)
    : cityPlan_(std::make_shared<ShowcaseCityPlan>(showcase)), showcase_(showcase),
      frame_(frame), island_(frame.terrainSeed, frame.coreBounds()) {
    island_.setGroundProfile([](std::uint64_t seed, glm::dvec2 p) {
        const double valley = 120.0 + 15.0 * std::sin(p.x / 550.0) + 13.0 * std::sin(p.y / 420.0);
        return glm::mix(valley, showcaseRelief(seed, p),
                        glm::smoothstep(950.0, 2800.0, glm::length(p)));
    });
    const auto addRoad = [&](Road road) {
        auto lo = road.pts.front(), hi = lo;
        for (const auto p : road.pts) lo = glm::min(lo, p), hi = glm::max(hi, p);
        roads_.lo = glm::min(roads_.lo, lo), roads_.hi = glm::max(roads_.hi, hi);
        roads_.bounds.push_back({lo, hi});
        roads_.roads.push_back(std::move(road));
    };
    if (showcase == Showcase::Highways) {
        island_.setGroundProfile(showcaseRelief);
        constexpr int side = 44;
        std::array<glm::dvec2, side * side> junctions;
        const auto junction = [&](int x, int z) {
            return junctions[std::size_t(z * side + x)];
        };
        for (int z = 0; z < side; ++z)
            for (int x = 0; x < side; ++x) {
                Rng r(rng::hash(seed(), 0x97, x, z));
                const auto p = (glm::dvec2(x, z) - (side - 1) * 0.5) * 125.0;
                junctions[std::size_t(z * side + x)] = p + glm::dvec2(
                    215.0 * std::sin(p.y / 640.0) + r.uniform(-55.0f, 55.0f),
                    250.0 * std::sin(p.x / 700.0) + r.uniform(-55.0f, 55.0f));
            }
        const auto highway = [&](glm::dvec2 a, glm::dvec2 b, std::uint64_t id) {
            const auto d = glm::normalize(b - a);
            const glm::dvec2 side(-d.y, d.x);
            Rng r(id);
            const double bend = r.uniform(0.08f, 0.13f) * glm::distance(a, b) * (r.chance(0.5f) ? 1.0 : -1.0);
            Road road{RoadKind::Highway, kHighwayWidth, 0.0, -1, false, {a}};
            for (int i = 1; i < 8; ++i) {
                const double t = i / 8.0;
                road.pts.push_back(glm::mix(a, b, t) + side * (bend * std::sin(3.141592653589793 * t)));
            }
            road.pts.push_back(b);
            road.layer = int(id % 8);
            addRoad(std::move(road));
        };
        // Join nearby sites whose diameter disk is empty, leaving irregular blocks and forks.
        for (int z = 0; z < side; ++z)
            for (int x = 0; x < side; ++x) {
                const auto a = junction(x, z);
                for (int nz = z; nz <= std::min(z + 2, side - 1); ++nz)
                    for (int nx = std::max(x - 2, 0); nx <= std::min(x + 2, side - 1); ++nx) {
                        if (nz == z && nx <= x) continue;
                        const auto b = junction(nx, nz);
                        const auto mid = (a + b) * 0.5;
                        const double radius = glm::distance(a, mid);
                        if (radius < 17.0 || radius > 150.0) continue;
                        bool clear = true;
                        for (int j = std::max(z - 3, 0); clear && j <= std::min(nz + 3, side - 1); ++j)
                            for (int i = std::max(std::min(x, nx) - 3, 0); clear && i <= std::min(std::max(x, nx) + 3, side - 1); ++i)
                                if (glm::distance(junction(i, j), mid) < radius - 1e-6) clear = false;
                        if (clear) highway(a, b, rng::hash(seed(), x, z, nx, nz));
                    }
            }
        return;
    }
    if (showcase == Showcase::Airports) {
        island_.setGroundProfile(showcaseAirportGround);
        return;
    }
    const bool farms = showcase == Showcase::Farms, dirt = showcase == Showcase::Dirt;
    const auto zone = farms ? grid::Zone::Rural : grid::Zone::Industrial;
    hoods_.push_back({.zone = farms ? grid::Zone::Residential : zone, .reach = 1200.0});
    const double pitch = farms ? 76.0 : 44.0, depth = farms ? 32.0 : 42.0;
    std::array<glm::dvec2, 2> previousEnds{};
    for (int row = -5; row <= 5; ++row) {
        const double z = row * (farms ? 167.0 : 146.0);
        const double half = pitch * 10.5;
        const double width = dirt || farms ? 8.0 : 13.0;
        const double sidewalk = dirt || farms ? 0.0 : 2.5;
        Rng r(rng::hash(seed(), 0xC08, row));
        const double phase = r.uniform(-0.4f, 0.4f);
        const auto point = [=](double x) {
            return glm::dvec2(x, z + 50.0 * std::sin(x / 205.0 + phase) +
                                24.0 * std::sin(x / 106.0 + 0.15 * row));
        };
        Road road{RoadKind::Street, width, sidewalk, 0, false, {}};
        road.dirt = dirt || farms;
        for (int i = 0; i <= 63; ++i) road.pts.push_back(point(glm::mix(-half, half, i / 63.0)));
        const std::array ends{road.pts.front(), road.pts.back()};
        addRoad(std::move(road));
        if (row > -5) {
            const int end = grid::floorMod(row, 2);
            const auto a = previousEnds[std::size_t(end)], b = ends[std::size_t(end)];
            Road connector{RoadKind::Street, width, sidewalk, 0, false, {a}};
            connector.dirt = dirt || farms;
            connector.layer = 1;
            for (int i = 1; i < 12; ++i) {
                const double t = i / 12.0;
                connector.pts.push_back(glm::mix(a, b, t) + glm::dvec2(
                    (end == 0 ? -1.0 : 1.0) * 55.0 * std::sin(3.141592653589793 * t), 0.0));
            }
            connector.pts.push_back(b);
            addRoad(std::move(connector));
        }
        previousEnds = ends;
        for (int column = -10; column <= 10; ++column)
            for (const int side : {-1, 1}) {
                const double x = column * pitch;
                const auto tangent = glm::normalize(point(x + 1.0) - point(x - 1.0));
                const glm::dvec2 front = double(side) * glm::dvec2(tangent.y, -tangent.x);
                const auto centre = point(x) - front * (depth * 0.5 + width * 0.5 + sidewalk + 2.0);
                const auto cell = grid::cellAt(centre.x, centre.y);
                plotIndex_[grid::key(cell)].push_back(std::uint32_t(plots_.size()));
                plots_.push_back({.centre = centre, .front = front,
                                  .size = {farms ? 23.0 : 37.0, depth}, .zone = zone,
                                  .seed = rng::hash(seed(), 0xB17D, row, column, side)});
            }
    }
}

std::vector<Airfield> Plan::showcaseAirfields(glm::dvec2 lo, glm::dvec2 hi) const {
    std::vector<Airfield> result;
    if (showcase_ != Showcase::Airports) return result;
    const glm::ivec2 first = glm::max(glm::ivec2(glm::floor(lo / kAirfieldPitch)), glm::ivec2(-kAirfieldHalfSites));
    const glm::ivec2 last = glm::min(glm::ivec2(glm::floor(hi / kAirfieldPitch)), glm::ivec2(kAirfieldHalfSites - 1));
    for (int z = first.y; z <= last.y; ++z)
        for (int x = first.x; x <= last.x; ++x) result.push_back(showcaseAirfield(seed(), {x, z}));
    return result;
}

const CityPlan& defaultCityPlan() {
    static const DefaultCityPlan plan;
    return plan;
}

void MetroLayout::append(MetroLayout other) {
    for (const auto& [key, district] : other.districts_)
        if (districts_.contains(key)) return;
    const auto metroOffset = metros_.size(), roadOffset = roads_.size();
    for (auto& metro : other.metros_) metros_.push_back(std::move(metro));
    for (auto& [key, district] : other.districts_) {
        district.metro += metroOffset;
        districts_.emplace(key, district);
    }
    for (auto& road : other.roads_) {
        road.metro += metroOffset;
        roads_.push_back(road);
    }
    for (auto& [key, ids] : other.roadIndex_) {
        auto& existing = roadIndex_[key];
        for (const auto id : ids) existing.push_back(roadOffset + id);
    }
}

}  // namespace town
