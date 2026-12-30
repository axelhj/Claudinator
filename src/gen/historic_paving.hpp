#pragma once

#include "gen/driveway_surface.hpp"
#include "gen/road_parts.hpp"
#include "gen/terrain_drape.hpp"
#include "gen/walk_clearance.hpp"

#include <algorithm>
#include <cmath>

namespace gen::stone {

// The fill beneath a raised public walk can cover the bottom tread of a
// long flight. Cut only the hidden slope where the threshold replaces it.
// Collect nearby flights even if their building belongs to the next cell.
struct StairAprons {
    std::vector<std::array<glm::vec3,4>> patches;
    void add(glm::dvec2 kerb,glm::dvec2 front,float top) {
        const auto d=glm::abs(kerb-grid::kCellSize*.5);
        if (std::max(d.x,d.y)>grid::kCellSize*.5+24.) return;
        const auto corner=[&](double x,double gap) {
            const auto v=kerb+x*glm::dvec2(front.y,-front.x)-front*gap;
            return glm::vec3(v.x,top,v.y);
        };
        patches.push_back({corner(-1.25,1.622),corner(1.25,1.622),
                           corner(1.25,-.011),corner(-1.25,-.011)});
    }
    void addStreets(std::vector<Vertex>& out,const town::Plan& plan,grid::CellCoord cell,int lod) const {
        const auto first=out.size();
        addRoads(out,plan,cell,lod);
        apply(out,first);
    }
    void apply(std::vector<Vertex>& out,std::size_t first) const {
        if (patches.empty()) return;
        roadparts::WalkClearance clip;
        for (const auto& p:patches) clip.addConvex(p[0],p[1],p[2],p[3]);
        clip.apply(out,first,true);
    }
};

// A complete run of small setts from the plinth to the raised public walk.
// Store the heights at the same section boundaries as the walk, once per
// side of a street. Adjacent owners share these joints even across cells.
class HistoricPaving {
    using P=glm::dvec2;
    struct Joint { double t,y; };
    struct Side {
        const town::Road* road;
        std::size_t segment;
        double sign;
        P start,axis;
        std::vector<Joint> joints;
    };
    const terrain::Island& land_;
    P origin_;
    int lod_;
    roadparts::Near near_;
    roadparts::StreetSurface surface_;
    std::vector<Side> sides_;

    const Side* find(P edge,P front) {
        for (const auto* road:near_.roads) {
            if (road->hood<0 || road->sidewalk<=0. || road->grade || road->layer) continue;
            const auto& path=road->pts;
            for (std::size_t i=0;i+1<path.size();++i) {
                const auto d=path[i+1]-path[i];
                const double len=glm::length(d);
                if (len<2.) continue;
                const auto axis=d/len;
                if (std::abs(glm::dot(front,axis))>.0001) continue;
                const auto rel=edge-path[i];
                const double t=glm::dot(rel,axis);
                if (t<0 || t>len || std::abs(glm::dot(rel,front)+road->halfCorridor())>.012) continue;
                const double sign=drape::cross(front,axis)>0 ? 1. : -1.;
                for (const auto& side:sides_)
                    if (side.road==road && side.segment==i && side.sign==sign) return &side;
                auto& side=sides_.emplace_back(road,i,sign,path[i],axis,std::vector<Joint>{});
                sample(side,len);
                return &side;
            }
        }
        return nullptr;
    }

    void sample(Side& side,double len) const {
        const auto& road=*side.road;
        const auto index=side.segment;
        const double offset=side.sign*road.halfCorridor();
        const auto across=P(-side.axis.y,side.axis.x);
        const auto add=[&](double t) {
            if (t<=0.) t+=roadparts::halfTurn(road,index)*offset;
            else if (t>=len) t-=roadparts::halfTurn(road,index+1)*offset;
            const auto at=side.start+t*side.axis+offset*across;
            const double h=surface_.height(at,town::roadHeight(land_,at),0.,roadparts::roadLodLift(lod_));
            side.joints.push_back({t,h+kKerbHeight+.012});
        };
        for (auto [start,end]:roadparts::sidewalkRuns(near_,road,index,side.sign)) {
            add(start);
            for (double t=start;t<end-1.e-6;) {
                double step=kRoadPiece*(1<<lod_);
                const auto local=side.start+t*side.axis-origin_;
                const auto far=local+side.axis*std::min(step,end-t);
                const auto edge=[](P q) {
                    const auto d=glm::min(q,grid::kCellSize-q);
                    return std::min(d.x,d.y);
                };
                if (std::min(edge(local),edge(far))<3.*kRoadPiece) step=kRoadPiece;
                if (surface_.nearby(side.start+side.axis*(t+.5*step),26.+step*.5)) step=2.;
                t=std::min(end,t+step);
                add(t);
            }
        }
        std::sort(side.joints.begin(),side.joints.end(),[](auto a,auto b){ return a.t<b.t; });
    }

    // Setts are actually sloped between the two surfaces. Use their true
    // normal for wet highlights. Discard slivers at exact terrain-grid hits.
    static void finish(std::vector<Vertex>& out,std::size_t start) {
        auto write=start;
        for (auto k=start;k+2<out.size();k+=3) {
            const auto a=out[k].pos;
            const auto n=glm::cross(out[k+1].pos-a,out[k+2].pos-a);
            const float length=glm::length(n);
            if (length<1.e-7f || n.y<0.f) continue;
            for (int j=0;j<3;++j) {
                out[write]=out[k+j];
                out[write++].normal=n/length;
            }
        }
        out.resize(write);
    }

public:
    HistoricPaving(const terrain::Island& land,P origin,int lod,const town::RoadNet& net,
                   const town::RoadView& roads)
        : land_(land),origin_(origin),lod_(lod),surface_(net,origin) {
        near_.net=&net;
        for (const auto& ref:roads.roads) {
            near_.roads.push_back(ref.road);
            surface_.add(*ref.road);
        }
        near_.collectBulbs();
    }

    static bool applies(const Placement& p) {
        return p.stone!=StoneHouse::None && !p.rowFloors && p.walk.width>0 && !p.walk.truck;
    }

    bool draw(std::vector<Vertex>& out,const TerrainSurface& terrain,P centre,const Placement& p,
              StairAprons* aprons=nullptr) {
        if (lod_>1 || !applies(p)) return false;
        const P front=glm::normalize(P(p.walk.front)),right(front.y,-front.x);
        // planWalk extends eight centimetres into the public walk. Stop the
        // new border at the outer edge, with only a tiny overlap at its lip.
        const double edge=p.walk.gate.y+p.walk.verge-.08;
        const double depth=edge-p.footprint.max.y;
        if (depth<=1.6) return false;
        const auto kerb=centre+front*edge;
        const auto* side=find(origin_+kerb,front);
        if (!side || side->joints.empty()) return false;
        const auto& joints=side->joints;
        const double middle=glm::dot(origin_+kerb-side->start,side->axis);
        const double flip=glm::dot(side->axis,right)>0 ? 1. : -1.;
        const double left=p.footprint.min.x,rightmost=p.footprint.max.x;
        std::vector<double> cuts{left,rightmost};
        for (const auto& knot:joints) {
            const double x=flip*(knot.t-middle);
            if (x>left && x<rightmost) cuts.push_back(x);
        }
        const auto topAt=[&](double t) {
            auto next=std::lower_bound(joints.begin(),joints.end(),t,[](const auto& k,double u){return k.t<u;});
            const auto& a=next==joints.begin() ? joints.front() : *std::prev(next);
            const auto& b=next==joints.end() ? joints.back() : *next;
            return b.t>a.t ? std::lerp(a.y,b.y,(t-a.t)/(b.t-a.t)) : a.y;
        };
        // At the second LOD the road lift can also hide a three-step tread.
        const bool steep=p.entry.count>=4 || (lod_ && p.entry.count==3);
        if (steep && aprons) {
            const double x=p.entry.start.x;
            aprons->add(kerb+right*x,front,float(topAt(middle+flip*x)));
        }
        if (steep) for (double dx:{-1.23,-.81,.81,1.23}) {
            const double x=p.entry.start.x+dx;
            if (x>left && x<rightmost) cuts.push_back(x);
        }
        std::sort(cuts.begin(),cuts.end());
        const auto point=[&](double x,double gap) { return kerb+right*x-front*gap; };
        const auto at=[&](P q,double ground,glm::vec3 normal) {
            const double x=glm::dot(q-kerb,right),gap=glm::dot(kerb-q,front);
            const double t=middle+x*flip;
            const double top=topAt(t);
            // Keep the last tread proud on the longest flights. The normal
            // grade is restored on both sides before the neighbouring plot.
            const double clear=std::abs(x-p.entry.start.x);
            const double blend=steep ? glm::smoothstep(.81,1.23,clear) : 1.;
            const double run=std::lerp(.81,1.6,blend);
            const double lift=std::lerp(walkLift(0),walkLift(lod_),blend);
            const double h=std::lerp(top,ground+lift,std::clamp(gap/run,0.,1.));
            // Use the outer band of the square's limestone paving. An along-
            // street origin preserves the bond at every individual threshold.
            const glm::vec2 uv(32.+2.*t,4.9+2.*(gap-.37));
            return Vertex{{float(q.x),float(h),float(q.y)},normal,uv,{1,1,1},unsigned(Material::Paving),0x53510002u};
        };
        const auto start=out.size();
        for (std::size_t i=1;i<cuts.size();++i) {
            const double l=cuts[i-1],r=cuts[i];
            if (r-l<.00001) continue;
            double back=-.031;
            for (double gap:{.81,1.6,depth+.024}) {
                const auto perimeter=[&](const drape::Sample& a,const drape::Sample& b) {
                    const double x=glm::dot(a.point-kerb,right),z=glm::dot(b.point-kerb,right);
                    const bool first=!(p.partyWalls&8) && std::abs(x-left)+std::abs(z-left)<1.e-6;
                    const bool last=!(p.partyWalls&2) && std::abs(x-rightmost)+std::abs(z-rightmost)<1.e-6;
                    if (!(first || last)) return;
                    auto end=[](const drape::Sample& s) {
                        auto v=s.top;
                        v.material=unsigned(Material::Kerb);
                        v.windowId=0;
                        auto bottom=v;
                        bottom.pos.y=std::min(v.pos.y,float(s.ground))-.06f;
                        return std::pair{v,bottom};
                    };
                    const auto [u,v]=end(a);
                    const auto [w,q]=end(b);
                    out.insert(out.end(),{u,v,q,u,q,w});
                };
                drape::polygon(out,terrain,{point(l,gap),point(l,back),point(r,back),point(r,gap)},0.,at,perimeter);
                back=gap;
            }
        }
        finish(out,start);
        return true;
    }
};

} // namespace gen::stone
