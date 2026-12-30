#include "gen/city_ground.hpp"
#include "gen/cell.hpp"
#include "parking_sites.hpp"
#include "mountain_grade.hpp"

#include "rng.hpp"
#include "regional_style.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

namespace gen {

bool isPark(const town::Plot& plot) {
    if (plot.news || plot.square || plot.parking != town::ParkingUse::None) return false;
    if (plot.park) return true;
    if (plot.site!=town::PublicSite::None || plot.rowFloors) return false;
    return plot.zone == grid::Zone::Downtown && !plot.civic && !plot.flex && float(rng::hash(plot.seed, 0x9A4C) % 1000) < kParkShare * 1000.0f;
}

// MetroLayout::district classifies a populated tile at >.05 coverage.
// Reuse that same sample for the pavement opacity. On other land only
// an actual city hood can qualify, so avoid the region slope and
// elevation survey in the common case of an unclaimed point.
static std::optional<float> builtFrontage(const town::Plan& plan,glm::dvec2 p) {
    const auto& metro=plan.metro();
    const auto* district=metro.tile(town::layoutAt(p));
    const float coverage=district ? metro.builtCoverage(p) : 1.f;
    if (district && coverage>.05f && pavedDistrict(district->use)) return coverage;
    const auto& hoods=plan.hoods();
    const auto& land=plan.island();
    if (!town::cityAt(hoods,town::hoodAt(land,hoods,p),p) ||
        town::slopeAt(land,p)>town::kMaxBuildSlope) return {};
    return coverage;
}

CityGround::CityGround(const town::Plan& plan, grid::CellCoord cell)
    : plan_(plan), roads_(plan.roadsNear(cell, kPaveReach)) {
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx) {
            const grid::CellCoord neighbour{cell.x+dx,cell.z+dz};
            const auto& view=plots_.emplace_back(plan.plotsAt(neighbour));
            std::optional<std::vector<Placement>> buildings;
            for (const auto& ref : view.plots) {
                const auto& plot = *ref.plot;
                downtown_ = downtown_ || plot.zone == grid::Zone::Downtown;
                if (plot.site==town::PublicSite::Paseo || plot.site==town::PublicSite::Plaza)
                    squares_.push_back(&plot);
                if (isPark(plot)) parks_.push_back(&plot);
                if (plot.parking != town::ParkingUse::None) parking_.push_back(&plot);
                if (!plot.outline.angular() && !plot.cornerShop) continue;
                // The display can face away from its own kerb at the point
                // of a deep wedge. Use only shops that were actually built.
                const auto centre=grid::cellOrigin(cell)+.5*grid::kCellSize;
                const auto half=glm::abs(plot.right())*(.5*plot.size.x)+
                                glm::abs(plot.front)*(.5*plot.size.y)+(plan.island().jungle() ? 26. : 16.);
                if (glm::any(glm::greaterThan(glm::abs(plot.centre-centre),half+.5*grid::kCellSize))) continue;
                if (!buildings) buildings=planCell(plan,neighbour);
                if (std::none_of(buildings->begin(),buildings->end(),
                                 [&](const auto& b){ return b.plot==ref.index; })) continue;
                const auto shape=plot.boundary();
                Shop shop{plot.centre,half,{}};
                shop.lot.count=shape.count;
                for (int i=0;i<shape.count;++i) shop.lot.vertices[i]=glm::vec2(shape[i]-plot.centre);
                shops_.push_back(shop);
            }
        }
    const glm::dvec2 o = grid::cellOrigin(cell);
    for (const auto& ref : roads_.roads) {
        // An expressway or its slip roads should never turn a vacant
        // interchange into an enormous concrete plaza.
        if (!ref.road->highwayRoute() && !ref.road->slip && !ref.road->dirt && ref.road->sidewalk>0.)
            streets_.push_back(ref.road);
        // Mountain road cuts also need the fine grid at a distance.
        if (highway_ || (!ref.road->highwayRoute() && !town::mountainRoad(*ref.road))) continue;
        const auto& line = ref.road->pts;
        for (std::size_t k = 1; k < line.size() && !highway_; ++k)
            highway_ = town::segmentDistance(o + grid::kCellSize * .5, line[k - 1], line[k]) <
                       grid::kCellSize * .708 + ref.road->halfCorridor() + 8.0;
    }
    for (const glm::dvec2 c : {o, o + glm::dvec2(grid::kCellSize, 0.0), o + glm::dvec2(0.0, grid::kCellSize),
                               o + glm::dvec2(grid::kCellSize), o + glm::dvec2(grid::kCellSize * 0.5)}) {
        if (downtown_) break;
        downtown_=builtFrontage(plan,c).has_value();
    }
    plantCorners(o);
}

// Plant the excess land between kerbs only when it is genuinely unclaimed.
// Building setbacks, private yards, service access and public plots keep the
// ground they were allocated. Choose the same corner on either side of a
// streaming boundary, including the 5 m falloff around the planting.
void CityGround::plantCorners(glm::dvec2 origin) {
    if (!downtown_ || streets_.empty() || !plan_.island().planetary() || plan_.island().desert()) return;
    std::vector<CornerGarden> candidates;
    const auto centre=origin+grid::kCellSize*.5;
    const auto near=[&](glm::dvec2 point,double margin) {
        const auto d=glm::abs(point-centre);
        return std::max(d.x,d.y)<=grid::kCellSize*.5+margin;
    };
    for(const auto* road:streets_) {
        if (road->hood<0 || road->sidewalk<1. || road->grade || road->layer!=0) continue;
        for(std::size_t k=1;k<road->pts.size();++k) {
            const auto a=road->pts[k-1],b=road->pts[k];
            const double length=glm::distance(a,b);
            if(length<17. || town::segmentDistance(centre,a,b)>grid::kCellSize*.71+48.) continue;
            const auto tangent=(b-a)/length;
            const int count=std::max(1,int(length/16.));
            const double pitch=length/count, along=glm::dot(tangent,centre-a);
            const int first=std::max(0,int(std::floor((along-240.)/pitch)));
            for(int j=first;j<count && j*pitch<along+240.;++j) for(double sign:{-1.,1.}) {
                const auto n=sign*glm::dvec2(tangent.y,-tangent.x);
                const auto p=a+tangent*((j+.5)*pitch)-n*(road->halfCorridor()+5.05);
                if(!near(p,18.)) continue;
                const auto seed=rng::hash(plan_.seed(),0xCA70,int(p.x*8.),int(p.y*8.));
                if(seed%8==0) continue;
                if (!cornerClear(p) || !builtFrontage(plan_,p)) continue;
                candidates.push_back({p,n,seed});
            }
        }
    }
    if (plan_.island().jungle()) {
        // Long, angled walls leave triangular pockets that were inside
        // the original rectangular yards. Keep away from the shopfront
        // and let the existing street trees compete for the same ground.
        for (const auto& shop:shops_) {
            const auto& q=shop.lot;
            for (int i=1;i<q.count;++i) {
                const auto a=glm::dvec2(q[i]),b=glm::dvec2(q.next(i));
                if (glm::distance(a,b)<12.) continue;
                const auto n=glm::normalize(glm::dvec2(b.y-a.y,a.x-b.x));
                for (double t:{.31,.74}) {
                    const auto p=shop.centre+glm::mix(a,b,t)-n*5.42;
                    if (!near(p,18.) || !cornerClear(p)) continue;
                    const auto seed=rng::hash(plan_.seed(),0xCA72,int(p.x*8.),int(p.y*8.));
                    candidates.push_back({p,n,seed});
                }
            }
        }
    }
    for(const auto& site:candidates) {
        if(!near(site.at,6.)) continue;
        // Nearby opposing road fronts compete by position, never iteration order.
        if (std::any_of(candidates.begin(),candidates.end(),[&](const auto& other) {
            return other.seed<site.seed && glm::distance(other.at,site.at)<11.;
        })) continue;
        gardens_.push_back(site);
    }
}

bool CityGround::cornerClear(glm::dvec2 p) const {
    for(const auto& view:plots_) for(const auto& ref:view.plots) {
        const auto& lot=*ref.plot;
        const auto d=p-lot.centre;
        if(std::max(std::abs(d.x),std::abs(d.y))>lot.size.x+lot.size.y+6.) continue;
        const auto gap=glm::abs(glm::dvec2(glm::dot(d,lot.right()),glm::dot(d,lot.front)))-lot.size*.5;
        if(std::max(gap.x,gap.y)>=4.95) continue;
        if(!plan_.island().jungle() || !lot.outline.angular() || lot.boundary().contains(p,-4.95))
            return false;
        // An unoccupied residential lot can retain a perimeter hedge.
        if (std::none_of(shops_.begin(),shops_.end(),[&](const auto& s){return s.centre==lot.centre;}))
            return false;
    }
    for(const auto& ref:roads_.roads) {
        const auto& r=*ref.road;
        for(std::size_t i=1;i<r.pts.size();++i)
            if(town::segmentDistance(p,r.pts[i-1],r.pts[i])<r.halfCorridor()+4.92) return false;
    }
    if(plan_.waterReserved(p,9.) || plan_.onAirfield(p,14.) || plan_.onHarbour(p,14.) ||
       plan_.nearRail(p,16.) || plan_.parkCoverage(p)>.2f) return false;
    const auto h=plan_.island().ground(p);
    for(const auto d:{glm::dvec2(4,0),glm::dvec2(0,4)})
        if(std::max(std::abs(plan_.island().ground(p+d)-h),std::abs(plan_.island().ground(p-d)-h))>.38) return false;
    return h>2.;
}

bool CityGround::parkPlot(glm::dvec2 p) const {
    for(const auto& site:gardens_) {
        const auto d=p-site.at;
        if(glm::dot(d,d)<14.44) return true;
    }
    for (const town::Plot* park : parks_) {
        const glm::dvec2 d = p - park->centre, h = park->size * 0.5 + 0.5;
        if (std::abs(glm::dot(d, park->right())) < h.x && std::abs(glm::dot(d, park->front)) < h.y) return true;
    }
    return false;
}

bool CityGround::pavedSquare(glm::dvec2 p,double margin) const {
    for(const auto* plot:squares_) {
        const auto d=p-plot->centre,h=plot->size*.5+margin;
        if(std::abs(glm::dot(d,plot->right()))<=h.x && std::abs(glm::dot(d,plot->front))<=h.y) return true;
    }
    return false;
}

// Unify the stone path at the windows with the coarse terrain mask.
// Bound the fade by distance to each finite wall, including the tip of
// an acute wedge. A line extension must not pave a whole empty block.
float CityGround::shopPaving(glm::dvec2 p) const {
    const bool green=plan_.island().jungle();
    const float full=green ? 1.4f : 5.5f,end=green ? 5.8f : 15.5f;
    float nearest=end*end;
    for (const auto& shop:shops_) {
        const auto d=glm::vec2(p-shop.centre);
        if (glm::any(glm::greaterThan(glm::abs(d),shop.half))) continue;
        bool inside=true;
        const auto& ring=shop.lot;
        for (int i=0;i<ring.count;++i) {
            const auto e=ring.next(i)-ring[i],q=d-ring[i];
            inside&=e.x*q.y<=e.y*q.x;
            const auto v=q-e*glm::clamp(glm::dot(q,e)/glm::dot(e,e),0.f,1.f);
            nearest=std::min(nearest,glm::dot(v,v));
        }
        if (inside || nearest<=full*full) return 1.f;
    }
    return nearest>=end*end ? 0.f : 1.f-glm::smoothstep(full,end,std::sqrt(nearest));
}

float CityGround::paved(glm::dvec2 p) const {
    if(pavedSquare(p)) return 1.f;
    if ((!downtown_ || streets_.empty()) && parking_.empty()) return 0.f;
    const float park = plan_.parkCoverage(p);
    if (park > 0.99f || plan_.waterReserved(p, 18.0)) return 0.0f;
    for (const auto* lot : parking_) {
        const auto d = p - lot->centre, h = town::parkingHalf(*lot);
        const double x = std::abs(glm::dot(d, lot->right())), z = glm::dot(d, lot->front);
        if ((x <= h.x && std::abs(z) <= h.y) || (x <= 3.2 && z >= h.y && z <= lot->size.y * 0.5 + 2.05)) return 1.0f;
    }
    if (!downtown_ || streets_.empty()) return 0.0f;
    if (glm::length(p - grid::kTownCentre) < town::kPlazaClear || parkPlot(p)) return 0.f;
    const auto built=builtFrontage(plan_,p);
    if (!built) return 0.f;
    const float apron=shopPaving(p);
    if (apron>=1.f) return 1.f-park;
    // On tropical residential streets keep just the public pavement
    // and a short verge. The front path and the shop apron are separate.
    const double reach=plan_.island().jungle() ? 6.5 :
                       glm::mix(19.,12.,double(town::mediterraneanSun(plan_,p)));
    double d=reach;
    for (const auto* road:streets_) {
        const double half=road->halfCorridor();
        for (std::size_t k=1;k<road->pts.size();++k) {
            const auto a=road->pts[k-1],b=road->pts[k];
            const auto pad=half+d;
            if (p.x<std::min(a.x,b.x)-pad || p.x>std::max(a.x,b.x)+pad ||
                p.y<std::min(a.y,b.y)-pad || p.y>std::max(a.y,b.y)+pad) continue;
            d=std::min(d,town::segmentDistance(p,a,b)-half);
            if (d<=reach-8.) return (1.f-park)*std::max(apron,*built);
        }
    }
    const float streets=(*built)*float(std::clamp((reach-d)/8.,0.,1.));
    return (1.f-park)*std::max(apron,streets);
}

}                  
