#pragma once

#include "gen/building.hpp"
#include "plan.hpp"
#include "urban_frontage.hpp"
#include "gen/placement.hpp"
#include "gen/city_ground.hpp"
#include "historic_quarter.hpp"

#include <algorithm>
#include <array>

namespace gen {
namespace {

inline bool workplace(const town::Neighbourhood& h) {
    return h.districtGroup>=128 && (h.zone==grid::Zone::Office || h.zone==grid::Zone::Industrial);
}

inline float streetOccupancy(float density, const town::Plot& p, const town::Neighbourhood& h) {
    if (p.rowFloors) return 1.f;
    if (workplace(h)) return std::max(.95f,density);
    if (density >= 1.f || !town::inUrbanCore(h,p.centre)) return density;
    return glm::mix(density,1.f,.43f);
}

inline Footprint buildingLot(BuildingType t, Footprint plot, Rng& r) {
    float fw = 1.0f, fd = 1.0f, set = 0.0f;
    switch (t) {
        case BuildingType::Office: fw = r.uniform(0.55f, 0.9f), fd = r.uniform(0.5f, 0.85f), set = r.uniform(2.0f, 8.0f); break;
        case BuildingType::Warehouse: fw = r.uniform(0.65f, 0.95f), fd = r.uniform(0.6f, 0.9f), set = r.uniform(3.0f, 8.0f); break;
        case BuildingType::HighRise: fw = r.uniform(.92f,.99f), fd = r.uniform(.91f,.99f), set = r.uniform(.85f,2.f); break;
        case BuildingType::Loft: fw = r.uniform(0.85f, 1.0f), fd = r.uniform(0.7f, 0.95f), set = r.uniform(1.9f, 3.4f); break;
        default: return plot;
    }
    const glm::vec2 size = plot.size();
    if (size.x>=62.f && size.y>=44.f && (t==BuildingType::Office || t==BuildingType::Warehouse)) {
        fw=std::max(fw,.91f);
        fd=std::max(fd,.87f);
        set=std::min(set,5.5f);
    }
    if (t == BuildingType::Warehouse) {

        // Preserve the loading hall depth and reserve a forecourt on deeper sites.
        if (size.x>=18.f && size.y>=29.f && set>4.1f) set=10.6f;
        set = std::min(set, std::max(0.f, size.y - 20.f));
        fd = std::max(fd, 20.f / size.y);
    }
    const float minimum = t == BuildingType::Office ? 9.0f : 0.0f;
    if (t == BuildingType::Office) set = std::min(set, std::max(0.0f, size.y - minimum));
    const float w = std::min(size.x, std::max(minimum, size.x * fw));
    const float d = std::min(std::max(minimum, size.y * fd), size.y - set);
    return {{-w * 0.5f, plot.max.y - set - d}, {w * 0.5f, plot.max.y - set}};
}

inline void setFrontage(Placement& p, const town::Plan& plan, const town::PlotView& view,
                        const town::PlotRef& ref, Rng& r) {
    const auto& plot=*ref.plot;
    const auto& h=*ref.hood;
    const glm::vec2 half(plot.size*.5);
    p.mediterranean=h.mediterranean;
    if (plan.island().jungle() && plan.showcase()==town::Showcase::None &&
        (plot.rowFloors || p.type==BuildingType::HighRise || p.type==BuildingType::Loft ||
         p.type==BuildingType::Office)) {
        // Retain a continuous shopfront at the market and leave garden space
        // behind it. The same compact form applies to ports and airport towns.
        p.type=BuildingType::Loft;
        p.mediterranean=true;
        p.rowFloors=std::uint8_t(2+p.seed%2);
        const float side=std::min(16.f,half.x);
        p.lot={{-side,std::max(-half.y,half.y-21.f)}, {side,half.y}};
        return;
    }
    if (plot.rowFloors) {
        p.rowFloors=plot.rowFloors;
        p.cornerShop=plot.cornerShop;
        p.type=BuildingType::Loft;
        // A street has a dominant finish. Brick shop-houses break up the
        // residential terraces. Keep warm plaster in Mediterranean districts.
        const auto street=rng::hash(plan.seed(),int(h.centre.x),int(h.centre.y));
        if (!p.cornerShop && !p.mediterranean && p.seed%5>=2)
            p.stone=((street&1) ^ (p.seed%7==0)) ? StoneHouse::Limestone : StoneHouse::Brownstone;
        if (p.mediterranean && p.rowFloors>4) p.avenue=true;
    } else {
        p.stone=town::stoneStyle(plan.seed(),h,plot);
    }
    if (p.stone!=StoneHouse::None) {
        if (ref.index < -1) p.partyWalls=town::partyWalls(view.tile->plots,-ref.index-2,isPark);
        else if (ref.index >= 0) p.partyWalls=town::partyWalls(plan.plots(),ref.index,isPark);
    }
    p.lot = h.oldTown || p.rowFloors ? Footprint{-half,half} : buildingLot(p.type,{-half,half},r);
}

// The high-rise business districts and industrial parks stay modern.
// Small settlements retain a few contemporary offices and workshops.
inline bool desertResidence(const town::Plan& plan,const town::PlotRef& ref) {
    const auto& plot=*ref.plot;
    const auto district=plan.metro().district(plot.centre);
    using D=town::District;
    // White courtyard houses cluster in the old lanes. A few streets of
    // traditional houses also survive within modern apartment districts.
    if (plot.cornerShop) return false;
    if (plan.island().planetary() && ref.index<-1 && !plot.rowFloors) {
        if (ref.hood->oldTown) return rng::hash(plot.seed,0xC178)%7!=0;
        if (district==D::InnerResidential && ref.hood->districtGroup &&
            rng::hash(plan.seed(),int(ref.hood->centre.x),int(ref.hood->centre.y))%4==0)
            return plot.size.x>=11. && plot.size.y>=14.;
    }
    if (!ref.hood->village &&
        (district==D::Downtown || district==D::Midtown || district==D::InnerResidential ||
         district==D::Commercial || plot.zone==grid::Zone::Industrial ||
         ((plan.frame().streaming || ref.hood->town==0) && plot.zone!=grid::Zone::Residential))) return false;
    return plot.zone==grid::Zone::Residential || plot.civic || rng::hash(plot.seed,0xC457)%16!=0;
}

struct Mix {
    float build;
    std::array<float, kBuildingTypes> weight;
};
constexpr std::array<Mix, 5> kMixes{{
    {0.95f, {0.35f, 0.65f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
    {0.93f, {0.97f, 0.03f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
    {0.75f, {0.03f, 0.0f, 0.97f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
    {0.75f, {0.10f, 0.0f, 0.0f, 0.0f, 0.90f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
    {1.0f, {0.0f, 0.0f, 0.30f, 0.70f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
}};
constexpr Mix kSuburb{0.85f, {0.0f, 0.0f, 0.08f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.92f, 0.0f}};
constexpr Mix kDense{0.9f, {0.02f, 0.0f, 0.98f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}};
constexpr Mix kMarketTown{.92f, {.0f,.0f,.0f,.0f,.0f,.0f,.0f,.29f,.71f,.0f}};
constexpr Mix kMetroCore{1.0f, {0.32f, 0.39f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.29f, 0.0f, 0.0f}};
constexpr Mix kMetroMidtown{0.97f, {0.42f, 0.13f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.45f, 0.0f, 0.0f}};
constexpr Mix kMetroHousing{0.93f, {0.0f, 0.56f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.44f, 0.0f, 0.0f}};
constexpr Mix kMetroSuburb{0.94f, {0.0f, 0.0f, 0.51f, 0.0f, 0.0f, 0.0f, 0.0f, 0.12f, 0.37f, 0.0f}};
constexpr float kTightPull = 3.4f;
constexpr Mix kCentre{0.95f, {0.4f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.6f, 0.0f, 0.0f}};
constexpr Mix kCity{0.95f, {0.4f, 0.25f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.35f, 0.0f, 0.0f}};
constexpr Mix kLowDowntown{0.9f, {0.35f, 0.0f, 0.0f, 0.0f, 0.2f, 0.0f, 0.0f, 0.45f, 0.0f, 0.0f}};
BuildingType pickType(float sample, const Mix& mix) {
    float total = 0.0f;
    for (float w : mix.weight) total += w;
    float u = sample * total;
    for (int t = 0; t < kBuildingTypes; ++t) {
        u -= mix.weight[std::size_t(t)];
        if (u < 0.0f) return BuildingType(t);
    }
    return BuildingType::Office;
}




inline float towerWeight(const town::Metro& metro, town::District use, glm::dvec2 p, float patch) {
    double distance = glm::distance(metro.centre,p);
    for (const auto& hub : metro.centres) distance = std::min(distance,glm::distance(p,hub));
    const auto core = float(1.-glm::smoothstep(325.,1650.,distance));
    const auto cluster = glm::smoothstep(.06f,.39f,patch);
    if (use==town::District::Downtown) return .09f + 1.65f*core + .56f*cluster;
    if (use==town::District::InnerResidential) return .006f + .17f*core + .39f*cluster*cluster;
    return .023f + .68f*core + .51f*cluster;
}

}
}
