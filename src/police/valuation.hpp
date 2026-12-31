#pragma once

#include "gen/ruins.hpp"
#include "metro.hpp"
#include "police/record.hpp"

namespace police {

inline constexpr Dollars kRoad=10'000;
inline double locationFactor(town::District area) {
    using D=town::District;
    switch (area) {
        case D::Upscale: return 1.8;
        case D::Downtown: return 1.55;
        case D::Commercial: case D::Midtown: return 1.25;
        case D::Farmstead: case D::Rural: return .8;
        default: return 1.;
    }
}

struct Property {
    glm::vec2 size{};
    double premium=1.;
    static Property at(const gen::Placement& p,town::District area) {
        using T=gen::BuildingType;
        const bool trade=p.dealership() || p.services || p.cornerShop ||
            (!p.apartments && (p.type==T::Office || p.type==T::HighRise ||
                               p.type==T::Warehouse || p.type==T::Flex || p.type==T::Loft));
        return {p.footprint.size(),locationFactor(area)*(trade ? 1.4 : 1.)};
    }
    Dollars cost(const fire::Structure* building) const {
        if (!building || size.x<=0.f || size.y<=0.f) return 0;
        const auto& s=*building;
        // A typical apartment occupies 80 square metres under a 3 m ceiling.
        // Calibrate the tapered debris pile against the same one-storey home.
        const double floor=double(size.x)*size.y;
        const double storeys=std::max(1,s.floors);
        const double maxVolume=3.*floor*storeys;
        double volume=0.;
        if (s.ruined()) {
            const float floors=std::clamp(float(storeys),1.f,12.f);
            const auto peak=gen::heapPeak(size,floors,s.stage);
            const auto reference=gen::heapPeak({8,10},1.f,fire::Stage::Rubble);
            volume=floor*3.*peak/reference;
        } else {
            const auto damage=[&](const fire::BurnArea& fire) {
                if (fire.radius<=0.f) return 0.;
                const double room=std::min(floor,3.141593*fire.radius*fire.radius);
                return room*std::max(1.f,fire.top-fire.bottom)*.12;
            };
            volume=damage(s);
            for (const auto& seat:s.extra) volume+=damage(seat);
            for (std::size_t i=0;i<s.breaches.size();++i) {
                const auto& b=s.breaches[i];
                if (b.glassOnly) continue;
                if (fire::slabGone(s.breaches,b.bottom)) {
                    const auto earlier=[&](const auto& other) { return !other.glassOnly && other.bottom==b.bottom; };
                    if (std::none_of(s.breaches.begin(),s.breaches.begin()+i,earlier))
                        volume+=floor*std::max(1.f,b.top-b.bottom);
                } else volume+=std::min(floor,2.*b.radius*b.radius)*std::max(1.f,b.top-b.bottom);
            }
            volume+=.6*s.broken.size();
        }
        return Dollars(std::llround(premium*std::min(volume,maxVolume)*(100000./240.)));
    }
};

inline Dollars treeCost(const fire::Trunk& tree,double road,double centre) {
    const double access=1.-glm::smoothstep(30.,1200.,road);
    const double urban=1.-glm::smoothstep(40.,900.,centre);
    const double base=10.+90.*access+urban*(690.-90.*access);
    const double size=tree.shrub() ? .06 : std::clamp(tree.tip()/12.,.25,4.);
    return Dollars(std::lround(base*size));
}

inline Dollars vehiclePrice(gen::Model model) {
    using M=gen::Model;
    switch (model) {
        case M::CafeBike: case M::CruiserBike: return 12'000;
        case M::SuperBike: return 22'000;
        case M::Saetta: case M::SaettaSport: return 240'000;
        case M::Executive: case M::Roadster: return 85'000;
        case M::BoxVan: case M::Van: case M::Pickup: return 46'000;
        case M::Semi: return 155'000;
        default: return 32'000;
    }
}

}
