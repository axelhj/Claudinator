#include "city_plan.hpp"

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

}  // namespace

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
