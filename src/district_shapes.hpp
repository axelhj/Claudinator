#pragma once

#include "gen/city_ground.hpp"
#include "layout.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace town::blocks {

struct CrossFront {
    double gap=7.6,turn=0.;
    bool found=false,right=false,front=false;
};

// Classify the *second* street beside a plot. Its bearing decides which
// side to clip and which way the site widens. A street-only layout or
// an outlying subdivision never needs the index.
class CrossStreets {
    struct Side { glm::dvec2 a,b,unit; double verge; };
    std::vector<Side> sides;
    std::unordered_map<std::uint64_t,std::vector<std::uint32_t>> bins;
    static glm::ivec2 bin(glm::dvec2 p) { return glm::ivec2(glm::floor(p/64.)); }

public:
    explicit CrossStreets(const RoadNet& net) {
        for (const auto& road:net.roads) {
            if (road.slip || road.dirt || road.highwayRoute() || road.sidewalk<.9 || road.layer) continue;
            const double extent=road.halfCorridor()+8.;
            for (std::size_t i=1;i<road.pts.size();++i) {
                const auto a=road.pts[i-1],b=road.pts[i];
                if (glm::distance(a,b)<.4) continue;
                const auto lo=bin(glm::min(a,b)-extent),hi=bin(glm::max(a,b)+extent);
                const auto id=std::uint32_t(sides.size());
                sides.push_back({a,b,glm::normalize(b-a),road.halfCorridor()});
                for (int z=lo.y;z<=hi.y;++z) for (int x=lo.x;x<=hi.x;++x)
                    bins[grid::pack(x,z)].push_back(id);
            }
        }
    }

    CrossFront beside(const Plot& p) const {
        CrossFront hit;
        for (int k:{2,3,0,1}) {
            const bool right=k==2 || k==1,front=k>=2;
            const auto corner=p.corner(k),out=right ? p.right() : -p.right();
            const auto cell=bin(corner);
            const auto it=bins.find(grid::pack(cell.x,cell.y));
            if (it==bins.end()) continue;
            for (const auto id:it->second) {
                const auto& road=sides[id];
                const double along=glm::dot(p.front,road.unit);
                if (std::abs(along)<.43) continue; // same street or a shallow bend
                const auto delta=closestOnSegment(corner,road.a,road.b)-corner;
                if (glm::dot(delta,out)<road.verge*.48) continue;
                const auto gap=glm::length(delta)-road.verge+(front ? 0. : .45);
                if (gap>=hit.gap) continue;
                hit={gap,glm::dot(road.unit,out)/along,true,right,front};
            }
        }
        return hit;
    }
};

inline Outline bevel(const Plot& p,std::uint8_t tilt) {
    // Keep at least a full casement in each bay on a compound radius.
    Outline corner{Profile::Bevel,tilt};
    if (corner.sides()>5 && std::min(p.size.x,p.size.y)<16.2) corner.tilt=tilt<16 ? 6 : 24;
    return corner;
}

inline Outline parcelShape(const Plot& p,const CrossFront& edge,std::uint64_t key) {
    const auto w=p.size.x,d=p.size.y;
    const auto amount=std::clamp(std::abs(edge.turn)*d/w,.0,1.);
    const auto degrees=std::uint8_t(std::clamp(int(7.*amount)+int((key/17)%4),0,7));
    const auto hand=std::uint8_t(edge.right ? 14-2*degrees : 16+2*degrees);
    if (w>=15.2 && d>=17.5 && d<1.38*w && w<1.42*d &&
        key%100<(edge.turn>.26 ? 65 : 24))
        return {Profile::Triangle,std::uint8_t(edge.right ? 18+key%14 : key%14)};
    if (edge.turn>.22 && key%5!=0)
        return {Profile::Skew,hand};
    if (edge.turn<-.24 && key%3==0)
        return {Profile::Splay,std::uint8_t(degrees*4+key%4)};
    return bevel(p,std::uint8_t(hand+int(edge.front)));
}

// Only a handful of market corners in a larger tropical town. Leave
// village streets, private gardens, and the great majority of ordinary
// shops alone. At most one deep market yard in each eligible town.
inline void marketCorners(std::vector<Plot>& plots,const LayoutTile& tile,const Metro& town) {
    if (town.population<10000 || tile.cell!=layoutAt(town.centre)) return;
    const CrossStreets streets(tile.streets);
    Plot* court=nullptr;
    double best=1.e6;
    for (auto& p:plots) {
        if (p.hood<=0 || p.square || p.civic || p.news || p.flex || p.tight ||
            p.parking!=ParkingUse::None || p.site!=PublicSite::None || p.zone!=grid::Zone::Residential ||
            gen::isPark(p) || p.size.x<12. || p.size.x>34. || p.size.y<14. || p.size.y>38.) continue;
        const double distance=glm::distance(p.centre,town.centre)/town.radius;
        if (distance>.81) continue;
        const auto key=rng::hash(p.seed,0xF061);
        if (p.size.x>=22.8 && p.size.y>=30.4) {
            const double score=distance+.3*double(key%103)/103.;
            if (score<best) { best=score; court=&p; }
            continue;
        }
        if (key%101>=13) continue;
        const auto edge=streets.beside(p);
        if (!edge.found) continue;
        p.outline=parcelShape(p,edge,key);
        p.rowFloors=std::uint8_t(2+(key/101)%2);
    }
    if (court) {
        const auto key=rng::hash(court->seed,0xF351);
        auto tilt=std::uint8_t(key%32);
        if (tilt>=7 && tilt<=13) tilt-=7;
        court->outline={Profile::Court,tilt};
        court->rowFloors=std::uint8_t(2+(key/32)%2);
    }
}

// In some cities a cluster of lanes follows the backs of tightly
// packed merchant houses. Decide the character at district scale before
// picking individual lots, so a walk can encounter several nearby bends.
inline bool windingCity(const Metro& metro) {
    // Capital surveys can each have the same local town index. Group
    // the districts by their actual city centre on the continent.
    const auto c=layoutAt(metro.centre);
    return rng::hash(0xBE17,c.x,c.y)%100<49;
}

inline Outline courtPlan(const Neighbourhood& h,const Plot& p,std::uint64_t key,bool original,bool winding) {
    auto tilt=std::uint8_t((key/53)%(original ? 32 : 16));
    if (tilt>=16) return {Profile::Court,tilt}; // broad service lanes with cellar access
    // The local town number can change when a neighbouring survey opens.
    const auto area=rng::hash(rng::hash(0xBE17,0),int(h.centre.x/510.),int(h.centre.y/510.));
    if (winding && (h.borough || area%100<70) && rng::hash(p.seed,0x5148)%100<78) {
        // Most necks are 2–3 m. Fewer than one in twenty is a single
        // file squeeze. The outer bays flare to 4–6 m at each return.
        constexpr std::uint8_t variant[]{7,7,7,7,8,8,8,9,9,9,9,10,10,11,11,11,11,12,13,13,13,13};
        return {Profile::Court,variant[rng::hash(key,0x371)%std::size(variant)]};
    }
    if (tilt>=7 && tilt<=13) tilt-=7;
    return {Profile::Court,tilt};
}

inline void designParcels(std::vector<Plot>& plots,const LayoutTile& tile,const Metro& metro,bool jungle) {
    if (jungle) return marketCorners(plots,tile,metro);
    const bool winding=windingCity(metro);
    if (!gen::pavedDistrict(tile.use) || plots.empty()) return;
    const CrossStreets streets(tile.streets);
    for (auto& p:plots) {
        if (p.hood<=0) continue;
        const auto& h=tile.hoods[std::size_t(p.hood)];
        if (p.square || p.civic || p.news || p.flex || p.tight || h.oldTown ||
            h.village || h.suburb || p.parking!=ParkingUse::None || p.site!=PublicSite::None ||
            p.zone!=grid::Zone::Downtown || gen::isPark(p)) continue;
        const auto key=rng::hash(p.seed,0xF061);
        if (p.cornerShop) {
            // A long mitre identifies an acute junction. Narrow the
            // street face while keeping the entrance on the bisector.
            const auto taper=std::uint8_t(std::clamp(int((p.verge-6.)*2.7),1,31));
            p.outline=key%4 ? Outline{Profile::Splay,taper} :
                              bevel(p,std::uint8_t((key/4)%16*2));
            continue;
        }
        const auto w=p.size.x,d=p.size.y;
        if (w<11.85 || d<12.5 || w>35. || d>38.) continue;
        const auto choice=rng::hash(key,0xADA)%100;
        if (w>=22. && d>=28.8 && choice<(h.borough ? 65 : 46)) {
            // Two independently serviced buildings and a through alley.
            p.outline=courtPlan(h,p,key,w>=22.8 && d>=30.4 && choice<23,winding);
        } else {
            if (choice>56) continue;
            const auto edge=streets.beside(p);
            if (!edge.found) continue;
            p.outline=parcelShape(p,edge,key);
        }
        if (!p.rowFloors) p.rowFloors=std::uint8_t(4+(key/9)%4);
    }
}

} // namespace town::blocks
