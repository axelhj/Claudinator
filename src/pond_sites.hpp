#pragma once
#include "province.hpp"

#include "plan.hpp"
#include "park_trails.hpp"
#include "planning_batch.hpp"
#include "survey.hpp"
#include "mountain_grade.hpp"
#include "rng.hpp"

#include <numbers>

namespace town::pond_sites {

// Build once, after authored layouts, grading, parking and road stops. A
// trial must leave its entire cut (including the dry bank) clear of them.
class Clearances {
    struct Obstacle { glm::dvec2 a,b; double radius; };
    std::unordered_map<std::uint64_t,std::vector<Obstacle>> index_;

    static glm::ivec2 bin(glm::dvec2 p) { return glm::ivec2(glm::floor(p/512.)); }
    void add(glm::dvec2 a,glm::dvec2 b,double radius) {
        const auto lo=bin(glm::min(a,b)-radius), hi=bin(glm::max(a,b)+radius);
        if ((hi.x-lo.x+1)*(hi.y-lo.y+1)>36 && glm::distance(a,b)>512.) {
            const auto mid=(a+b)*.5;
            add(a,mid,radius);
            add(mid,b,radius);
            return;
        }
        for (int z=lo.y;z<=hi.y;++z) for (int x=lo.x;x<=hi.x;++x)
            index_[grid::pack(x,z)].push_back({a,b,radius});
    }
    void path(const std::vector<glm::dvec2>& pts,double radius) {
        for (std::size_t k=1;k<pts.size();++k) add(pts[k-1],pts[k],radius);
    }
public:
    explicit Clearances(const Plan& plan,std::span<const Railway> otherExpress={}) {
        for (const auto& road:plan.roads().roads) path(road.pts,road.halfCorridor()+10.);
        for (const auto& road:plan.metro().roads()) add(road.a,road.b,26.);
        const auto express=[&](const Railway& rail) {
            for (std::size_t k=0;k<rail.pts.size();++k) add(rail.pts[k],rail.pts[rail.next(k)],39.);
        };
        express(plan.railway());
        for (const auto& line:otherExpress) express(line);
        for (const auto& line:plan.localRail().lines) {
            const auto& pts=line.route.pts;
            for (std::size_t k=0;k<pts.size();k+=6)
                add(pts[k],pts[std::min(k+6,pts.size())%pts.size()],65.);
        }
        for (const auto& st:plan.localRail().stations)
            if (st.walk.road>=0) add(st.walk.from,st.walk.to,12.);
        for (const auto& plot:plan.plots()) add(plot.centre,plot.centre,glm::length(plot.size)*.5+7.);
        for (const auto& sq:plan.roads().squares) {
            add(sq.centre,sq.centre,glm::length(sq.size)*.5+10.);
            add(sq.civic,sq.civic,glm::length(sq.civicSize)*.5+10.);
        }
        for (const auto& stop:plan.stops()) add(stop.centre,stop.centre,62.);
        for (const auto& t:plan.tracks()) if (!t.pts.empty()) {
            path(t.pts,9.);
            add(t.pts.front(),t.pts.front(),80.);
        }
    }
    void protectStreams(const terrain::Watershed& water) { protectStreams(water.reaches()); }
    void protectStreams(std::span<const terrain::RiverReach> reaches) {
        for (const auto& reach:reaches)
            add(reach.from.position,reach.to.position,1.6*std::max(reach.from.halfWidth,reach.to.halfWidth)+14.);
    }
    bool clear(glm::dvec2 p,double radius) const {
        const auto lo=bin(p-radius), hi=bin(p+radius);
        for (int z=lo.y;z<=hi.y;++z) for (int x=lo.x;x<=hi.x;++x) {
            const auto it=index_.find(grid::pack(x,z));
            if (it==index_.end()) continue;
            for (const auto& o:it->second)
                if (segmentDistance(p,o.a,o.b)<radius+o.radius) return false;
        }
        return true;
    }
};

class Distribution {
    std::unordered_map<std::uint64_t,std::vector<glm::dvec2>> towns_,ponds_;
    static glm::ivec2 bin(glm::dvec2 p) { return glm::ivec2(glm::floor(p/5500.)); }
    static bool near(const auto& index,glm::dvec2 p,double radius) {
        const auto lo=bin(p-radius),hi=bin(p+radius);
        for (int z=lo.y;z<=hi.y;++z) for (int x=lo.x;x<=hi.x;++x) {
            const auto it=index.find(grid::pack(x,z));
            if (it==index.end()) continue;
            for (const auto q:it->second) if (glm::dot(p-q,p-q)<radius*radius) return true;
        }
        return false;
    }
    static void add(auto& index,glm::dvec2 p) {
        const auto b=bin(p);
        index[grid::pack(b.x,b.y)].push_back(p);
    }
public:
    explicit Distribution(const Plan& plan) {
        for (const auto& t:plan.towns()) add(towns_,t.centre);
    }
    void plant(glm::dvec2 p) { add(ponds_,p); }
    bool nearTown(glm::dvec2 p) const { return near(towns_,p,4200.); }
    bool tooClose(glm::dvec2 p,double r) const { return near(ponds_,p,r); }
};

inline bool ruralTile(const Plan& plan,glm::dvec2 p,double radius) {
    const auto lo=layoutAt(p-radius), hi=layoutAt(p+radius);
    for (int z=lo.y;z<=hi.y;++z) for (int x=lo.x;x<=hi.x;++x) {
        const glm::ivec2 tile(x,z);
        if (plan.metro().tile(tile) || plan.metroPark(tile) ||
            settlementDistrict(plan,tile)!=District::Rural) return false;
    }
    return true;
}

inline bool availableGap(const Plan& plan,glm::dvec2 p,double radius) {
    const auto cell=layoutAt(p);
    if (layoutAt(p-radius)!=cell || layoutAt(p+radius)!=cell || plan.metroPark(cell)) return false;
    const auto streets=plan.roadLayout(cell);
    if (!streets) return true;
    for (const auto& road:streets->roads)
        for (std::size_t k=1;k<road.pts.size();++k)
            if (segmentDistance(p,road.pts[k-1],road.pts[k])<radius+road.halfCorridor()+8.) return false;
    const auto tile=plan.layout(cell);
    for (const auto& plot:tile->plots)
        if (glm::distance(p,plot.centre)<radius+glm::length(plot.size)*.5+7.) return false;
    for (const auto& square:tile->streets.squares) {
        if (glm::distance(p,square.centre)<radius+glm::length(square.size)*.5+10. ||
            glm::distance(p,square.civic)<radius+glm::length(square.civicSize)*.5+10.) return false;
    }
    return true;
}

inline bool excavate(const Plan& plan,terrain::Pond& lake) {
    const auto& land=plan.island();
    const auto p=lake.centre;
    const double r=lake.reach();
    if (glm::length(p)<r+380. || land.massif().reserves(p,r) || land.shore(p)<r+54. ||
        plan.onAirfield(p,r+140.) || plan.onHarbour(p,r+110.) || plan.waterReserved(p,r+28.)) return false;
    if (const auto& old=plan.lake();old && glm::all(glm::greaterThan(p+r+150.,old->lo)) &&
        glm::all(glm::lessThan(p-r-150.,old->hi))) return false;
    double lo=land.groundBeforeRoadCuts(p),hi=lo;
    const bool wide=lake.half.x>=180.;
    const int n=wide ? 32 : 16;
    for (int i=0;i<n;++i) {
        const double a=i*(2.*std::numbers::pi/n);
        const auto q=lake.edge({std::cos(a),std::sin(a)});
        if (plan.waterReserved(q,lake.blend+14.)) return false;
        const double h=land.groundBeforeRoadCuts(q);
        lo=std::min(lo,h);
        hi=std::max(hi,h);
        if (lo<3.2 || hi-lo>lake.blend*(wide ? .59 : .34)) return false;
    }
    lake.surface=float(glm::mix(lo,hi,wide ? .15 : .34)-.36);
    lake.depth=std::min(lake.depth,lake.surface-1.25f);
    return true;
}

inline terrain::Pond make(Rng& rng,glm::dvec2 axis,double major,bool urban) {
    terrain::Pond lake;
    lake.axis=axis;
    lake.half={major,major*rng.uniform(.63f,.93f)};
    lake.depth=std::clamp(float(lake.half.y)*.105f,1.8f,10.f);
    lake.blend=urban ? 11. : std::clamp(.24*major,16.,29.);
    lake.urban=urban;
    lake.bend=rng.uniform(-.103f,.103f);
    lake.scallop=rng.uniform(-.052f,.052f);
    if (urban && major>=29. && lake.bend<-.054) {
        lake.rim=terrain::Pond::Rim::Canal;
        lake.half.y=std::max(13.,major*.41);
        lake.depth=float(.13*lake.half.y);
    } else if (!urban && major>=37. && major<78. && lake.bend>.083) {
        lake.rim=terrain::Pond::Rim::Dam;
        lake.bend=lake.scallop=0.;
    }
    return lake;
}

inline bool interior(glm::dvec2 p,double margin) {
    const auto d=glm::abs(p-province::centre(province::cell(p)));
    return std::max(d.x,d.y)<province::span*.5-margin;
}

inline void lakeDistricts(const Plan& plan,const Clearances& mask,Distribution& spacing,
                          std::vector<terrain::Pond>& ponds) {
    const auto& land=plan.island();
    const auto extent=plan.bounds().half();
    const auto add=[&](glm::dvec2 p,glm::dvec2 axis,double major,Rng& rng,bool pass) {
        auto lake=make(rng,axis,major,false);
        lake.centre=p;
        lake.blend=std::clamp(.36*major,68.,154.);
        lake.bend=std::copysign(.076+std::abs(lake.bend)*.27,lake.bend);
        lake.scallop=std::copysign(.035+std::abs(lake.scallop)*.34,lake.scallop);
        const double r=lake.reach();
        if (plan.frame().streaming && !interior(p,r+1000.)) return false;
        if (glm::any(glm::greaterThan(glm::abs(p)+r,extent)) || spacing.tooClose(p,r+820.) ||
            land.shore(p)<r+72. || !mask.clear(p,r+12.) || !ruralTile(plan,p,r+36.) ||
            !excavate(plan,lake) || plan.farmland(p)) return false;
        lake.depth=std::min({lake.surface-1.25f,22.f,float(.066*lake.half.y)});
        if (pass || rng.chance(.59f)) lake.islet=std::clamp(.195*lake.half.y,25.,46.);
        ponds.push_back(lake);
        spacing.plant(p);
        return true;
    };
    for (const auto& road:plan.roads().roads) {
        if (road.slip || !road.continental || road.pts.size()<3) continue;
        const bool pass=mountainRoad(road);
        const auto start=road.pts.front();
        Rng rng(rng::hash(plan.seed(),0x741A,int(start.x),int(start.y),int(road.kind)));
        double next=pass ? 92. : rng.uniform()*16400.;
        for (std::size_t k=1;k<road.pts.size();++k) {
            const auto d=road.pts[k]-road.pts[k-1];
            const double length=glm::length(d);
            for (;next<length;next+=pass ? 315. : rng.uniform(12600,20100)) {
                const auto axis=d/length;
                const auto anchor=road.pts[k-1]+axis*next;
                const auto normal=glm::dvec2(-axis.y,axis.x);
                Rng keyed(rng::hash(plan.seed(),0x741B,int(anchor.x),int(anchor.y)));
                auto& draw=plan.frame().streaming ? keyed : rng;
                const double major=pass ? draw.uniform(180,296) : draw.uniform(198,421);
                const double gap=major*1.56+draw.uniform(51,168);
                for (double side:{-1.,1.})
                    if (add(anchor+normal*(gap*side),axis,major,draw,pass)) break;
            }
            next-=length;
        }
    }

    constexpr double stride=116000.;
    const auto count=glm::ivec2(glm::ceil(extent/stride));
    const auto [low,high]=province::range(plan.frame(),stride,count);
    for (int z=low.y;z<high.y;++z) for (int x=low.x;x<high.x;++x) {
        Rng rng(rng::hash(plan.seed(),0x7A25,x,z));
        const auto p=(glm::dvec2(x,z)+glm::dvec2{rng.uniform(),rng.uniform()})*stride;
        if (land.shore(p)<520.) continue;
        const double a=rng.uniform()*std::numbers::pi;
        add(p,{std::cos(a),std::sin(a)},rng.uniform(186,444),rng,false);
    }
}

}

namespace town {

inline std::vector<terrain::Pond> placePonds(const Plan& plan,pond_sites::Clearances& mask,const Survey* survey) {
    using namespace pond_sites;
    Distribution spacing(plan);
    const auto urbanLakes=plan.island().ponds().all();
    for (const auto& lake:urbanLakes) spacing.plant(lake.centre);
    std::vector<terrain::Pond> ponds;

    // Keep each park independent of worker order. Try the largest basin
    // first, then look for smaller ponds in other clearings off the paths.
    std::vector<std::vector<terrain::Pond>> sites(plan.parks().size());
    planBatch<64>(sites.size(),[&](std::size_t index) {
        if (survey && survey->cancelled()) return;
        const auto& park=plan.parks()[index];
        if (!park.promenade.empty()) return;
        const double radius=std::min(park.radius.x,park.radius.y);
        const auto tile=layoutAt(park.centre);
        Rng rng(rng::hash(plan.seed(),0xCA11,tile.x,tile.y));
        const auto side=glm::dvec2(-park.along.y,park.along.x);
        const int start=rng.below(4);
        const std::size_t target=radius<310. ? rng.range(1,2) : rng.range(1,3);
        auto& group=sites[index];
        for (int j=0;j<16 && group.size()<target;++j) {
            const int quadrant=(start+j)%4;
            const double x=rng.uniform(.17f,.26f)*(quadrant&1 ? 1. : -1.);
            const double z=rng.uniform(.22f,.31f)*(quadrant&2 ? 1. : -1.);
            const double scale=group.empty() ? .20 : .13;
            const double major=std::min(124.,radius*scale)*rng.uniform(.82f,1.08f)*(1.-.17*(j/4));
            if (major<13.) continue;
            auto lake=make(rng,park.along,major,true);
            lake.blend=std::clamp(major*.2,8.,24.);
            const auto p=park.centre+park.along*(park.radius.x*x)+side*(park.radius.y*z);
            lake.centre=p;
            const double r=lake.reach();
            if (park.onPitch(p,r+8.) || gen::onTrail(&park,p,r+5.) ||
                std::any_of(group.begin(),group.end(),[&](const auto& other) {
                    return glm::distance(p,other.centre)<r+other.reach()+18.;
                }) || !mask.clear(p,r) || !excavate(plan,lake)) continue;
            const auto roads=plan.roadsNear(p-r-36.,p+r+36.);
            bool clear=true;
            for (const auto& ref:roads.roads) {
                const auto& pts=ref.road->pts;
                for (std::size_t k=1;k<pts.size();++k)
                    if (segmentDistance(p,pts[k-1],pts[k])<r+ref.road->halfCorridor()+9.) clear=false;
            }
            if (clear) group.push_back(lake);
        }
    });
    // Greenways in the gaps between Midtown blocks have no MetroPark.
    // Survey a sample of those districts, keeping the whole bank inside
    // the same layout and clear of local plots and streets.
    std::vector<std::uint64_t> districts;
    for (const auto& [key,tile]:plan.metro().districts())
        if (tile.use==District::Midtown && !plan.metroPark(tile.cell) &&
            rng::hash(plan.seed(),0xCA1A,key)%3==0) districts.push_back(key);
    std::sort(districts.begin(),districts.end());
    const auto base=sites.size();
    sites.resize(base+districts.size());
    planBatch<8,1>(districts.size(),[&](std::size_t index) {
        const auto key=districts[index];
        const auto centre=layoutCentre(plan.metro().districts().at(key).cell);
        Rng rng(rng::hash(plan.seed(),0xCA1A,key));
        const int start=rng.below(256);
        // Stride coprime to 256 visits each clearing once. Progressively
        // smaller basins leave a chance for tightly built neighbourhoods.
        for (int i=0;i<256;++i) {
            if (survey && survey->cancelled()) return;
            const int j=(start+i*117)%256;
            const auto p=centre+glm::dvec2(j%16-7.5,j/16-7.5)*117.;
            const double major=rng.uniform(65,105)*(1.-i*.003);
            auto lake=make(rng,{1.,0.},major,true);
            lake.centre=p;
            lake.blend=std::max(11.,major*.2);
            const double r=lake.reach()+14.;
            if (!mask.clear(p,r) || !excavate(plan,lake) || !availableGap(plan,p,r)) continue;
            sites[base+index].push_back(lake);
            break;
        }
    });
    for (const auto& group:sites) for (const auto& lake:group) {
        ponds.push_back(lake);
        spacing.plant(lake.centre);
    }

    const auto& roads=plan.roads().roads;
    for (const bool fill:{false,true}) for (std::size_t i=0;i<roads.size();++i) {
        if (survey) survey->check();
        const auto& road=roads[i];
        if (road.slip || road.dirt || road.pts.size()<2 || !plan.roadHasAccess(i)) continue;
        const bool urban=road.hood>=0;
        if (fill && (road.continental || road.kind==RoadKind::Street)) continue;
        const auto start=grid::cellAt(road.pts.front().x,road.pts.front().y);
        Rng rng(rng::hash(plan.seed(),0xF15A,start.x,start.z,int(road.pts.front().x),int(road.pts.front().y)));
        const double step=fill ? 152. : (urban ? 69. : (!road.continental ? 245. : 600.));
        double next=rng.uniform()*step;
        for (std::size_t k=1;k<road.pts.size();++k) {
            const auto d=road.pts[k]-road.pts[k-1];
            const double length=glm::length(d);
            for (;next<length;next+=step*rng.uniform(.73f,1.27f)) {
                const auto along=d/length;
                const auto anchor=road.pts[k-1]+along*next;
                const bool outskirts=spacing.nearTown(anchor);
                const double gap=fill ? (outskirts ? 1730. : 5250.) : (urban ? 535. : (outskirts ? 1450. : 4640.));
                if (plan.frame().streaming && !interior(anchor,gap+340.)) continue;
                Rng keyed(rng::hash(plan.seed(),0xF15B,int(anchor.x),int(anchor.y),int(fill)));
                auto& draw=plan.frame().streaming ? keyed : rng;
                if (spacing.tooClose(anchor,gap)) continue;
                const double major=fill ? draw.uniform(18,30) : urban ? draw.uniform(20,40) :
                    (outskirts && draw.below(4)!=0 ? draw.uniform(22,52) :
                    (draw.below(5)==0 ? draw.uniform(83,171) : draw.uniform(31,80)));
                auto lake=make(draw,along,major,urban);
                const double r=lake.reach();
                const auto side=glm::dvec2(-along.y,along.x)*(draw.below(2) ? -1. : 1.);
                const double distance=r+road.halfCorridor()+(urban ? draw.uniform(17,57) : draw.uniform(12,26));
                for (const double sign:{-1.,1.}) {
                    lake.centre=anchor+side*(distance*sign);
                    const auto p=lake.centre;
                    if (!mask.clear(p,r)) continue;
                    const bool rural=ruralTile(plan,p,r+16.);
                    if ((!rural && !fill) || !excavate(plan,lake)) continue;
                    if (!rural && !availableGap(plan,p,r+12.)) continue;
                    if (!rural) lake.urban=true;
                    if (major>=53. && plan.farmland(p)) continue;
                    ponds.push_back(lake);
                    spacing.plant(p);
                    break;
                }
            }
            next-=length;
        }
    }
    mask.protectStreams(plan.island().watershed());
    lakeDistricts(plan,mask,spacing,ponds);
    ponds.insert(ponds.end(),urbanLakes.begin(),urbanLakes.end());
    return ponds;
}

}
