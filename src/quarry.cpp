#include "quarry.hpp"

#include "noise.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <numbers>

namespace terrain {

using Point=glm::dvec2;

Point Quarry::bend(double fraction) const {
    if (hillside) return world({-turn,-rim()-turn*(1.-fraction)});
    const double a=fraction*std::numbers::pi*.5;
    return world({-turn*std::cos(a),-rim()-turn+turn*std::sin(a)});
}

Point Quarry::ramp(double fraction) const {
    if (hillside) return world({-turn,glm::mix(-rim(),.11*radius,fraction)});
    const double angle=sweep*fraction;
    return world(Point(std::sin(angle),-std::cos(angle))*glm::mix(rim(),toe(),fraction));
}

double Quarry::rampHeight(double fraction) const {
    if (hillside) return floor();
    // Drop in proportion to arc length as the curve tightens, so that
    // the final bend down to the working floor stays comfortable.
    return top-depth*fraction*(rim()+glm::mix(rim(),toe(),fraction))/(rim()+toe());
}

static double yardDistance(Point p,double radius) {
    const auto d=glm::abs(p-Point(35.,-radius-37.))-Point(64.,23.);
    return glm::length(glm::max(d,Point(0.)));
}

bool Quarry::clearOf(Point p,double margin) const {
    const auto delta=p-centre;
    const double far=reach()+margin;
    if (glm::dot(delta,delta)>far*far) return true;
    const auto q=local(p);
    if (glm::length(q)<radius+15.+margin || yardDistance(q,radius)<11.+margin) return false;
    return std::abs(q.x+turn)>17.+margin || q.y< -setback()-margin || q.y> -rim();
}

// Grade a flat crown into the existing rise behind the road. Two
// converging straight cuts meet a third straight face across the back.
// At the front, the floor runs out onto the apron without a pit rim.
static QuarrySurface hillsideCut(const Quarry& site,Point p,double natural) {
    const double r=site.radius;
    const double extent=1.-glm::smoothstep(.72*r,r+10.,glm::length(p));
    const double cap=extent*glm::smoothstep(-.84*r,-.17*r,p.y);
    const double inside=std::min(.39*r-p.y,.49*r-.34*p.y-std::abs(p.x));
    const double cut=extent*glm::smoothstep(-4.,3.,inside);
    const double face=cap*(1.-glm::smoothstep(3.,7.,std::abs(inside)));
    const double apron=1.-glm::smoothstep(0.,11.,yardDistance(p,r));
    const double lane=glm::length(p-Point(-site.turn,std::clamp(p.y,-site.setback(),.11*r)));
    const double entry=glm::smoothstep(site.shoulder,site.shoulder+14.,p.y+site.setback());
    const double haul=(1.-glm::smoothstep(10.,17.,lane))*entry;
    const double hill=glm::mix(natural,site.top+site.depth,cap);
    const double h=glm::mix(hill,site.floor(),std::max({cut,apron,haul}));
    const auto track=(1.-glm::smoothstep(5.,9.,lane))*entry;
    return {h,float(std::max({cut,apron,haul,face})),float(track),float(face)};
}

QuarrySurface Quarry::surface(Point p,double natural) const {
    if (clearOf(p)) return {natural};
    const auto q=local(p);
    if (hillside) return hillsideCut(*this,q,natural);
    const double distance=glm::length(q);
    const double broken=distance+6.*noise::gradient(seed,q/47.)+2.6*noise::gradient(seed+1,q/19.);
    const double step=std::clamp((.946-broken/radius)*benches/.626,0.,double(benches));
    const double t=glm::fract(step);
    const double cut=(std::floor(step)+glm::smoothstep(.10,.51,t))/benches;
    double h=glm::mix(natural,floor(),cut);
    const float face=float(glm::smoothstep(.05,.2,t)*(1.-glm::smoothstep(.42,.58,t)));

    // Match the straight entrance and its quarter turn to the beginning
    // of the spiral. Distance to the outside of either endpoint is radial.
    const auto arc=q+Point(0.,rim()+turn);
    double approach=glm::length(q-Point(-turn,std::clamp(q.y,-setback(),-rim()-turn)));
    if (arc.x<=0. && arc.y>=0.) approach=std::min(approach,std::abs(glm::length(arc)-turn));
    const double entry=glm::smoothstep(shoulder,shoulder+14.,q.y+setback());
    double angle=std::atan2(q.x,-q.y);
    if (angle<sweep*.5-std::numbers::pi) angle+=2.*std::numbers::pi;
    const double u=std::clamp(angle/sweep,0.,1.);
    const double spiral=angle>0. && angle<sweep ? std::abs(distance-glm::mix(rim(),toe(),u)) :
        glm::distance(p,ramp(u));
    const double lane=std::min(approach,spiral);
    const double apron=1.-glm::smoothstep(0.,11.,yardDistance(q,radius));
    const double haul=(1.-glm::smoothstep(10.,17.,lane))*entry;
    h=glm::mix(h,top,apron);
    h=glm::mix(h,approach<spiral ? top : rampHeight(u),haul);

    const double rock=1.-glm::smoothstep(.92,1.,broken/radius);
    const float exposed=float(std::max({rock,apron,haul}));
    const float track=float((1.-glm::smoothstep(5.,9.,lane))*entry);
    return {h,exposed,track,face*float(1.-haul)};
}

Quarries::Quarries(std::vector<Quarry> sites) : sites_(std::move(sites)) {
    for (std::size_t i=0;i<sites_.size();++i) {
        const auto& q=sites_[i];
        const double r=q.reach()+256.;
        const auto min=square(q.centre-r),max=square(q.centre+r);
        for (int z=min.y;z<=max.y;++z) for (int x=min.x;x<=max.x;++x) {
            const auto b=bit({x,z});
            occupied_[b/64]|=std::uint64_t(1)<<(b%64);
            tiles_.push_back({grid::pack(x,z),i});
        }
    }
    std::sort(tiles_.begin(),tiles_.end(),[](auto a,auto b){return a.key<b.key;});
    for (std::size_t i=1;i<tiles_.size();++i) assert(tiles_[i-1].key!=tiles_[i].key);
}

const Quarry* Quarries::near(Point p) const {
    const auto cell=square(p);
    const auto b=bit(cell);
    if (!(occupied_[b/64]&(std::uint64_t(1)<<(b%64)))) return nullptr;
    const auto key=grid::pack(cell.x,cell.y);
    const auto it=std::lower_bound(tiles_.begin(),tiles_.end(),key,[](auto a,auto k){return a.key<k;});
    return it!=tiles_.end() && it->key==key ? &sites_[it->site] : nullptr;
}

const Quarry* Quarries::nearCell(grid::CellCoord cell) const {
    const auto lo=grid::cellOrigin(cell);
    const auto* site=near(lo);
    return site && glm::distance(site->centre,glm::clamp(site->centre,lo,lo+grid::kCellSize))<=site->reach()+40.
        ? site : nullptr;
}

double Quarries::ground(Point p,double natural) const {
    const auto* site=near(p);
    return site ? site->surface(p,natural).height : natural;
}

}
