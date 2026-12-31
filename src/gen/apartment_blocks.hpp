#pragma once

#include "gen/cell.hpp"
#include "gen/front_walk.hpp"
#include "gen/port_access.hpp"
#include "gen/apartment_plan.hpp"
#include "rng.hpp"

namespace gen::apartments {

inline bool selected(std::uint64_t seed,std::size_t city) {
    return city%3!=rng::hash(seed,0xF1A75,city/3)%3;
}

inline bool eligible(const town::Plan& plan,const town::PlotRef& ref) {
    using D=town::District;
    const auto& p=*ref.plot;
    const auto& h=*ref.hood;
    if (plan.island().jungle() || h.village || h.oldTown || p.civic || p.tight || p.rowFloors ||
        plan.showcase()!=town::Showcase::None || p.size.x<11. || p.size.y<12. ||
        (p.zone!=grid::Zone::Residential && p.zone!=grid::Zone::Downtown)) return false;
    const auto* tile=plan.metro().tile(town::layoutAt(p.centre));
    const auto zone=tile ? tile->use : D::Rural;
    std::size_t city=0;
    if (tile) {
        if (zone!=D::InnerResidential && zone!=D::Midtown && zone!=D::Suburb && zone!=D::Downtown) return false;
        city=tile->metro;
    } else {
        const auto id=std::size_t(h.town);
        if (id>=plan.towns().size() || !plan.towns()[id].city || h.suburb) return false;
        city=plan.metro().metros().size()+id;
    }
    if (plan.frame().streaming) {
        const auto centre=tile ? plan.metro().metros()[tile->metro].centre : plan.towns()[h.town].centre;
        city=grid::pack(int(centre.x),int(centre.y));
    }
    if (!selected(plan.seed(),city)) return false;
    if (h.avenue && zone!=D::InnerResidential) return false;
    if (p.size.x>80. || p.size.y>65.) return false;
    const auto ward=rng::hash(plan.seed(),0x7416,int(h.centre.x),int(h.centre.y));
    // A few whole outer wards mix walk-up flats with adjoining homes.
    // Avoid scattering individual apartment towers over every street.
    if (zone==D::Suburb && (h.dense ? ward%5>1 : ward%7!=0)) return false;
    if (zone!=D::InnerResidential && ward%5==4) return false;
    const auto chance=zone==D::InnerResidential ? 92u : p.zone==grid::Zone::Downtown ? 31u : 66u;
    return rng::hash(p.seed,0xBF4)%100<chance;
}

struct Wing {
    float x=0,front=0,width=0,depth=0;
    std::uint8_t storeys=0;
};

struct Layout {
    Wing wings[3]{};
    int count=0;
};

// A bar, two offset wings or a three-sided court. Keep each stair and
// doorway on the street side. The individual volumes can be occupied,
// culled and demolished independently, even on a stepped foundation.
inline Layout layout(glm::vec2 size,std::uint64_t seed,bool central) {
    Layout out;
    if (size.x<11.f || size.y<12.f) return out;
    Rng r(rng::hash(seed,0x357A));
    const int type=r.range(0,5);
    const int count=size.x>=34.f && type!=0 ? 3 : size.x>=23.f && type!=1 ? 2 : 1;
    const float gap=type==0 ? 2.45f : .91f;
    const float usable=size.x-1.42f-(count-1)*gap;
    const float inner=count==1 ? usable : count==3 ?
        std::clamp(usable*r.uniform(.29f,.42f),9.6f,usable-19.2f) :
        std::clamp(usable*r.uniform(.37f,.63f),9.5f,usable-9.5f);
    const float depth=size.y-2.56f;
    const int floors=central ? r.range(5,9) : r.range(3,7);
    float x=.71f-.5f*size.x;
    for (int i=0;i<count;++i) {
        const float width=count==1 || i==1 ? inner : (usable-inner)/(count-1);
        const bool shorter=type==2 ? i!=1 : type==3 ? i==0 : type==4 ? i+1==count : i==1;
        const float pull=std::min(depth-8.8f,std::min(9.4f,depth*(shorter ? .36f : .035f)));
        const float length=std::min(depth-pull,r.uniform(15.f,25.f));
        const int change=shorter ? -2 : type==5 && i==0 ? 3 : r.range(-1,1);
        const auto height=std::uint8_t(std::clamp(floors+change,3,11));
        out.wings[i]={x+width*.5f,.5f*size.y-1.89f-pull,width,length,height};
        x+=width+gap;
    }
    out.count=count;
    return out;
}

template<class Fits>
bool build(std::vector<Placement>& out,const town::Plan& plan,const town::PlotRef& ref,glm::dvec2 origin,Fits fits) {
    if (!eligible(plan,ref)) return false;
    const auto& plot=*ref.plot;
    const auto key=rng::hash(plot.seed,0xF1A7,int(plot.centre.x),int(plot.centre.y));
    const float strip=plot.size.x>=11.f+town::Precinct::laneWidth ? town::Precinct::laneWidth : 0.f;
    const auto scheme=layout(glm::vec2(plot.size)-glm::vec2(strip,0),key,plot.zone==grid::Zone::Downtown);
    const auto start=out.size();
    for (int i=0;i<scheme.count;++i) {
        const auto& w=scheme.wings[i];
        Placement b;
        b.plot=ref.index;
        b.type=BuildingType::Loft;
        b.seed=rng::hash(key,i);
        b.apartments=w.storeys;
        b.mediterranean=ref.hood->mediterranean;
        b.lot={{-.5f*w.width,w.front-w.depth},{.5f*w.width,w.front}};
        b.forward=glm::vec2(plot.front);
        auto part=plot;
        part.centre+=plot.right()*double(w.x-.5f*strip);
        if (strip>0 && i+1==scheme.count) b.carport=Carport::Street;
        part.size.x=w.width;
        b.centre=glm::vec2(part.centre-origin);
        b.footprint=footprintOf(b.model());
        if (!fits(b)) {
            out.resize(start);
            return false;
        }
        // An independent level threshold for every shop. Steeper lots
        // keep the single stepped residential entrance.
        if (!b.entry.count && b.base-b.footing<.75f)
            b.street=streetUse(b.footprint,b.seed,plot.zone==grid::Zone::Downtown);
        planWalk(b,part,origin);
        if (b.street!=StreetLevel::Housing)
            b.walk.width=b.walk.mouth=b.footprint.size().x*.5f-.28f;
        carport::fit(b,plan.island(),origin);
        out.push_back(b);
    }
    return out.size()>start;
}
}
