#pragma once

#include "gen/row_house.hpp"
#include "gen/front_walk.hpp"
#include "gen/hillside.hpp"

namespace gen::row {

// Keep the old merchant terraces, the large garden lots and village
// houses. Residential side streets get groups of two to five homes.
inline bool eligible(const town::Plan& plan,const town::PlotRef& ref) {
    const auto& plot=*ref.plot;
    const auto& h=*ref.hood;
    if (plot.zone!=grid::Zone::Residential || plot.rowFloors || plot.cornerShop || h.oldTown ||
        h.avenue || h.village || plan.showcase()!=town::Showcase::None ||
        plot.size.x<15.6 || plot.size.x>42. || plot.size.y<14. || plot.size.y>42.) return false;
    const auto key=rng::hash(plan.seed(),0x41BC,int(h.centre.x),int(h.centre.y));
    const auto district=ref.index<-1 ? plan.metro().district(plot.centre) : town::District::Rural;
    const bool urban=district==town::District::InnerResidential || district==town::District::Midtown;
    const bool outer=district==town::District::Suburb || plan.frame().streaming;
    const auto chance=urban ? 36 : outer ? 22 : h.dense ? 6 : 2;
    const auto weight=key%5==0 ? 2*chance : key%5==1 ? chance/4 : chance;
    return int(rng::hash(plot.seed,0xCC45)%100)<weight;
}

template<class Overlaps>
bool build(std::vector<Placement>& out,const town::Plan& plan,const town::PlotRef& ref,
           glm::dvec2 origin,Overlaps overlaps) {
    if (!eligible(plan,ref)) return false;
    const auto& plot=*ref.plot;
    const auto key=rng::hash(plot.seed,0xA72D,int(plot.centre.x),int(plot.centre.y));
    Rng r(key);
    const auto spec=details(key);
    const float rent=ref.hood->suburb ? .32f : r.uniform(.28f,.8f);
    const int count=std::min(5,int((plot.size.x-1.3)/7.12));
    const float width=std::min(8.84f,(float(plot.size.x)-1.3f)/count);
    const float setback=r.uniform(2.42f,3.54f);
    const float depth=std::min(r.uniform(10.24f,14.f),float(plot.size.y)-setback-1.12f);
    const float frontage=float(plot.size.y*.5);
    const float door=frontage-setback;
    std::array<Placement,5> homes{};
    float base=0.f;
    const auto parcel=[&](int i) {
        auto unit=plot;
        unit.size.x=width;
        unit.centre+=plot.right()*(double(width)*(i+.5-.5*count));
        return unit;
    };
    for (int i=0;i<count;++i) {
        auto& b=homes[i];
        b.plot=ref.index;
        b.type=BuildingType::RowHouse;
        b.rowHouse=r.chance(rent) ? RowHouse::Rented : RowHouse::Owned;
        b.row=spec;
        b.row.number+=i*2;
        b.seed=rng::hash(key,i);
        b.partyWalls=std::uint8_t((i>0 ? 8 : 0)|(i+1<count ? 2 : 0));
        b.lot=b.footprint={{-.5f*width,door-depth},{.5f*width,door}};
        b.forward=glm::vec2(plot.front);
        b.centre=glm::vec2(parcel(i).centre-origin);
        if (glm::any(glm::lessThan(b.centre,glm::vec2(0))) ||
            glm::any(glm::greaterThan(b.centre,glm::vec2(grid::kCellSize))) ||
            overlaps(b) || !fitPad(plan.island(),origin,b,frontage)) return false;
        base=std::max(base,b.base);
    }
    // One continuous ridge. Check the lowest stoop again after lifting
    // its foundation to the high end of a sloping street.
    for (int i=0;i<count;++i) {
        auto& b=homes[i];
        if (base-b.base>.92f) return false;
        if (base>b.base) {
            b.base=base;
            b.entry={};
            if (!fitEntrance(plan.island(),origin,b,frontage)) return false;
        }
        planWalk(b,parcel(i),origin);
    }
    out.insert(out.end(),homes.begin(),homes.begin()+count);
    return true;
}

}
