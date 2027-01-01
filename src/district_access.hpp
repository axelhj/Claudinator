#pragma once

#include "district_junctions.hpp"
#include "district_groups.hpp"
#include "district_links.hpp"
#include "street_setback.hpp"

#include <algorithm>
#include <array>
#include <vector>

namespace town::blocks {

inline void hillsideSeam(std::vector<Road>& roads,const Plan& plan,glm::ivec2 cell,
                         glm::ivec2 dir,int town) {
    if (!plan.island().planetary() || plan.island().jungle()) return;
    const auto normal=dir.x ? glm::dvec2(1.,0.) : glm::dvec2(0.,1.);
    const glm::dvec2 tangent(normal.y,normal.x);
    const auto start=glm::dvec2(glm::max(cell,cell+dir))*kLayoutSize;
    const auto& land=plan.island();
    constexpr double reach=159.;
    for (int i=0;i<17;++i) {
        const auto point=start+tangent*(kLayoutSize*(.1+.05*((i*7+8)%17)));
        if (land.shore(point)<110. || plan.nearRail(point,32.) ||
            plan.onHarbour(point,32.) || plan.onAirfield(point,44.) ||
            plan.waterReserved(point,25.) || slopeAt(land,point)>.135) continue;
        for (const double offset:{0.,.55,-.55}) {
            const auto across=glm::normalize(normal+tangent*offset);
            const auto a=point-across*reach,b=point+across*reach;
            bool clear=true;
            double previous=0.;
            for (int k=-8;k<=8 && clear;++k) {
                const auto p=point+across*(reach*k/8.);
                const auto y=land.ground(p);
                clear=(k==-8 || std::abs(y-previous)<=reach*.125/8.) && land.shore(p)>=85. &&
                      !plan.nearRail(p,32.) && !plan.onAirfield(p,44.) && !plan.onHarbour(p,32.) &&
                      !plan.waterReserved(p,25.);
                previous=y;
            }
            if (!clear || crossesInterchange(plan.roads(),a,b)) continue;
            const auto end=dir.x+dir.y>0 ? a : b;
            roads.push_back({RoadKind::Collector,7.,1.7,-1,false,{point,(point+end)*.5,end},0,town});
            return;
        }
    }
}

// Both tiles survey the same full block before building their own
// half. Continue ordinary streets as well as collectors so the grid
// stays aligned through the streamed layout boundaries.
inline std::vector<Road> gridSeams(const Plan& plan,const DistrictTile& tile) {
    const auto& metro=plan.metro();
    const int town=metro.metros()[tile.metro].town;
    const auto& land=plan.island();
    const StreetSetback guard(plan,layoutCentre(tile.cell),kLayoutSize);
    std::vector<Road> roads;
    for (glm::ivec2 dir:{glm::ivec2(1,0),{-1,0},{0,1},{0,-1}}) {
        const auto neighbour=tile.cell+dir;
        const auto* next=metro.tile(neighbour);
        if (!next || next->metro!=tile.metro || next->use==District::Docks || next->use==District::Airport) continue;
        const auto origin=glm::dvec2(glm::max(tile.cell,neighbour))*kLayoutSize;
        const auto normal=glm::dvec2(glm::abs(dir));
        const auto tangent=glm::dvec2(normal.y,normal.x);
        for (int i=0;i<kGridCount;++i) {
            const auto seam=origin+tangent*((i+.5)*kGridPitch);
            const auto a=seam-normal*(.5*kGridPitch),b=seam+normal*(.5*kGridPitch);
            if (!guard.clear(a,b,6.5,plan.metroPark(tile.cell)) ||
                !guard.clear(a,b,6.5,plan.metroPark(neighbour))) continue;
            double prior=0.;
            bool dry=true;
            for (int k=0;k<=8 && dry;++k) {
                const auto p=glm::mix(a,b,k/8.);
                const double h=land.ground(p);
                dry=land.shore(p)>85. && !plan.onHarbour(p,28.) && !plan.nearRail(p,23.) &&
                    !plan.waterReserved(p,21.) && (!k || std::abs(h-prior)<=kGridPitch*.125/8.);
                prior=h;
            }
            if (!dry) continue;
            const auto end=dir.x+dir.y>0 ? a : b;
            const bool collector=(i-kGridCount/2)%4==0;
            roads.push_back({collector ? RoadKind::Collector : RoadKind::Street,collector ? 9. : 7.5,
                             2.,-1,false,{seam,end},0,town});
        }
    }
    return roads;
}

class Access {
    struct Mouth {
        std::array<glm::dvec2,4> arms{};
        unsigned count=0;
        void add(glm::dvec2 direction) {
            if (count<arms.size()) arms[count++]=glm::normalize(direction);
        }
        bool accepts(glm::dvec2 heading) const {
            if (count==arms.size()) return false;
            for (unsigned i=0;i<count;++i)
                if (glm::dot(arms[i],heading)>.7) return false;
            return true;
        }
    };
    struct Link {
        glm::dvec2 from,to;
        std::size_t street,segment;
        double distance;
    };

    const Plan& plan;
    RoadNet& net;
    RoadComponents components;
    const std::size_t count;
    const glm::dvec2 lo,hi;
    std::vector<bool> reached;
    std::vector<std::size_t> regional;
    JunctionMap<Mouth> mouths;

    bool accepts(glm::dvec2 p,glm::dvec2 heading) const {
        const auto it=mouths.find(JunctionKey(p));
        return it==mouths.end() || it->second.accepts(heading);
    }

    void consider(std::vector<Link>& links,glm::dvec2 from,std::size_t street,const Road& road) const {
        if (road.highwayRoute() || road.slip || road.dirt) return;
        for (std::size_t k=1;k<road.pts.size();++k) {
            const auto a=road.pts[k-1],b=road.pts[k];
            if (glm::any(glm::lessThan(from+420.,glm::min(a,b))) ||
                glm::any(glm::greaterThan(from-420.,glm::max(a,b)))) continue;
            auto to=closestOnSegment(from,a,b);
            if (glm::distance(to,a)<17.) to=a;
            else if (glm::distance(to,b)<17.) to=b;
            const double gap=glm::distance(from,to);
            if (gap<16. || gap>420.) continue;
            if (glm::any(glm::lessThan(to,lo)) || glm::any(glm::greaterThan(to,hi))) continue;
            const auto heading=(to-from)/gap;
            if (std::abs(glm::dot(heading,b-a))>.73*glm::distance(a,b) ||
                !accepts(from,heading) || !accepts(to,-heading)) continue;
            if (street>=count && !atGrade(plan.roads(),street-count,to)) continue;
            links.push_back({from,to,street,k,gap});
        }
    }

    bool clear(const Link& link,const StreetSetback& setback,const MetroPark* park) const {
        const auto a=link.from,b=link.to;
        if (!setback.clear(a,b,5.25,park) || crossesInterchange(plan.roads(),a,b)) return false;
        const auto low=glm::min(a,b)-12.,high=glm::max(a,b)+12.;
        const auto blocked=[&](const Road& road) {
            for (std::size_t k=1;k<road.pts.size();++k) {
                const auto p=road.pts[k-1],q=road.pts[k];
                if (glm::any(glm::lessThan(glm::max(p,q),low)) || glm::any(glm::greaterThan(glm::min(p,q),high))) continue;
                if (segmentDistance(a,p,q)<.02 || segmentDistance(b,p,q)<.02) continue;
                const double margin=5.5+road.halfCorridor();
                if (segmentCross(a,b,p,q) || segmentDistance(p,a,b)<margin || segmentDistance(q,a,b)<margin ||
                    segmentDistance(a,p,q)<margin || segmentDistance(b,p,q)<margin) return true;
            }
            return false;
        };
        for (const auto& road:net.roads) if (blocked(road)) return false;
        for (auto index:regional) if (blocked(plan.roads().roads[index])) return false;
        const int probes=std::max(2,int(std::ceil(link.distance/24.)));
        double previous=plan.island().ground(a);
        for (int j=0;j<=probes;++j) {
            const auto p=glm::mix(a,b,double(j)/probes);
            const double y=plan.island().ground(p);
            if (plan.onAirfield(p,25.) || plan.onHarbour(p,25.) || plan.nearRail(p,20.) ||
                plan.island().shore(p)<60. || plan.waterReserved(p,21.) ||
                std::abs(y-previous)*probes>link.distance*.125) return false;
            previous=y;
        }
        return true;
    }

    bool connect(std::size_t root,const StreetSetback& setback,const MetroPark* park,bool local=false) {
        JunctionSet checked;
        std::vector<Link> links;
        int town=0;
        for (std::size_t i=0;i<count;++i) {
            const auto& road=net.roads[i];
            if (components.root(i)!=root || road.hood<=0) continue;
            town=road.town;
            for (const auto from:road.pts) {
                if (!checked.emplace(from).second || mouths[JunctionKey(from)].count>=4) continue;
                for (std::size_t j=0;j<count;++j) if (reached[components.root(j)]) consider(links,from,j,net.roads[j]);
                if (!local) for (auto j:regional) consider(links,from,count+j,plan.roads().roads[j]);
            }
        }
        std::stable_sort(links.begin(),links.end(),[](const auto& x,const auto& y) { return x.distance<y.distance; });
        for (const auto& link:links) {
            if (local && link.distance>299.) break;
            if (!clear(link,setback,park)) continue;
            if (link.street<count) {
                insertNode(net.roads[link.street],link.segment,link.to);
                components.connect(root,link.street);
            }
            mouths[JunctionKey(link.from)].add(link.to-link.from);
            mouths[JunctionKey(link.to)].add(link.from-link.to);
            net.roads.push_back({RoadKind::Collector,7.,1.75,-1,false,{link.from,link.to},0,town});
            return true;
        }
        return false;
    }

    void knit(const LayoutTile& tile,const StreetSetback& setback,const MetroPark* park) {
        std::vector<double> length(count);
        for (std::size_t i=0;i<count;++i) {
            const auto& road=net.roads[i];
            if (road.hood<=0 || !tile.hoods[road.hood].districtGroup) continue;
            const auto root=components.root(i);
            if (!reached[root]) continue;
            for (std::size_t k=1;k<road.pts.size();++k) length[root]+=glm::distance(road.pts[k],road.pts[k-1]);
        }
        const auto best=std::size_t(std::max_element(length.begin(),length.end())-length.begin());
        std::vector<std::size_t> outside;
        for (std::size_t i=0;i<count;++i) if (length[i]>0. && i!=best) outside.push_back(i);
        if (outside.empty()) return;
        auto exits=std::move(reached);
        reached.assign(count,false);
        reached[best]=true;
        bool joined;
        do {
            joined=false;
            for (auto root:outside) if (components.root(root)!=best && connect(root,setback,park,true)) joined=true;
        } while (joined);
        reached=std::move(exits);
    }

public:
    Access(const Plan& source,LayoutTile& tile)
        : plan(source),net(tile.streets),components(net),count(net.roads.size()),
          lo(glm::dvec2(tile.cell)*kLayoutSize),hi(lo+kLayoutSize),reached(count) {
        const auto centre=(lo+hi)*.5;
        auto& backbone=plan.roads();
        for (std::size_t id=0;id<backbone.roads.size();++id)
            if (backbone.near(id,centre,kLayoutSize*.5+28.)) regional.push_back(id);
        std::vector<bool> active(count),managed(count);
        for (std::size_t i=0;i<count;++i) {
            const auto root=components.root(i);
            const auto& road=net.roads[i];
            if (road.hood>0) {
                const auto& h=tile.hoods[road.hood];
                active[root]=true;
                if (h.districtGroup || h.polygonSides) managed[root]=true;
            }
            if (road.hood<0 && road.kind!=RoadKind::Collector) reached[root]=true;
            if (reached[root]) continue;
            for (const auto p:road.pts) {
                if (glm::any(glm::lessThanEqual(p,lo+.01)) || glm::any(glm::greaterThanEqual(p,hi-.01))) {
                    reached[root]=true;
                    break;
                }
            }
        }
        for (std::size_t i=0;i<count;++i) {
            const auto root=components.root(i);
            if (reached[root]) continue;
            for (auto id:regional) {
                if (reached[root]) break;
                const auto& road=backbone.roads[id];
                if (road.slip || road.highwayRoute()) continue;
                for (const auto p:net.roads[i].pts) {
                    if (reached[root] || !backbone.near(id,p,.01)) continue;
                    for (std::size_t k=1;k<road.pts.size();++k)
                        if (segmentDistance(p,road.pts[k-1],road.pts[k])<.01 && atGrade(backbone,id,p)) {
                            reached[root]=true;
                            break;
                        }
                }
            }
        }
        std::vector<std::size_t> need;
        for (std::size_t i=0;i<count;++i) if (active[i] && !reached[i]) need.push_back(i);
        if (need.empty() && std::count(managed.begin(),managed.end(),true)<2) return;
        for (const auto& road:net.roads) for (std::size_t k=1;k<road.pts.size();++k) {
            const auto a=road.pts[k-1],b=road.pts[k];
            if (glm::distance(a,b)<.01) continue;
            mouths[JunctionKey(a)].add(b-a);
            mouths[JunctionKey(b)].add(a-b);
        }
        const StreetSetback setback(plan,centre,kLayoutSize,districtBasin(plan,tile.cell));
        const auto* park=plan.metroPark(tile.cell);
        bool opened;
        do {
            opened=false;
            for (auto root:need) if (!reached[root] && connect(root,setback,park))
                reached[root]=opened=true;
        } while (opened);
        knit(tile,setback,park);
        if (std::all_of(need.begin(),need.end(),[&](auto root){return reached[root];})) return;

        std::vector<bool> built(tile.hoods.size());
        std::size_t next=0;
        for (std::size_t i=0;i<net.roads.size();++i) {
            if (i<count) {
                const auto root=components.root(i);
                if (managed[root] && !reached[root]) continue;
            }
            if (net.roads[i].hood>0) built[net.roads[i].hood]=true;
            if (i!=next) net.roads[next]=std::move(net.roads[i]);
            ++next;
        }
        net.roads.resize(next);
        for (std::size_t i=1;i<built.size();++i) if (!built[i]) {
            tile.hoods[i].districtGroup=tile.hoods[i].polygonSides=0;
            tile.hoods[i].borough=false;
        }
        std::erase_if(net.squares,[&](const auto& sq){return sq.hood>0 && !built[sq.hood];});
    }
};

inline void connectBlocks(const Plan& plan,LayoutTile& tile) {
    if (std::none_of(tile.hoods.begin(),tile.hoods.end(),[](const auto& h){return h.districtGroup || h.polygonSides;})) return;
    uniqueStreetRuns(tile.streets);
    Access access(plan,tile);
}

}
