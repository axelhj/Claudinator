#pragma once

#include "district_corner_plots.hpp"
#include "gen/cell.hpp"
#include "gen/brownfield.hpp"
#include "plan.hpp"
#include "parcel_view.hpp"
#include "urban_flyovers.hpp"
#include "views.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string_view>

namespace views {

namespace districts {

inline View camera(View v,const town::Plan& plan,glm::dvec2 eye,double level,glm::dvec2 at,double target,float fov) {
    const auto point=[&](glm::dvec2 p,double y) {
        return glm::vec3(p.x,y-plan.island().ground(p),p.y);
    };
    v.pos=point(eye,level);
    v.target=point(at,target);
    v.fov=fov;
    return v;
}

inline const town::Waterfront* circuit(const town::Plan& plan,const terrain::Pond& lake) {
    const auto& walks=plan.waterfronts();
    for (const auto id:walks.in(grid::cellAt(lake.centre.x,lake.centre.y))) {
        const auto* path=walks.find(plan,id);
        if (path && &plan.island().ponds().all()[path->pond]==&lake) return path;
    }
    return nullptr;
}

inline View lakeside(View view,const town::Plan& plan,bool close) {
    double best=0.;
    for (const auto& lake:plan.island().ponds().all()) {
        if (!lake.urban || lake.half.x<180.) continue;
        const auto tile=plan.layout(town::layoutAt(lake.centre));
        if (!tile) continue;
        const auto* walk=circuit(plan,lake);
        if (close) {
            if (!walk) continue;
            for (const auto& bay:walk->bays) {
                if (bay.use!=town::Waterfront::Use::Pavilion) continue;
                const auto& q=walk->ring[bay.station];
                const glm::dvec2 side(-q.outward.y,q.outward.x);
                for (const double sign:{-1.,1.}) {
                    const auto from=q.edge(-9.8)+side*(sign*12.7),to=q.edge(.59)-side*(sign*2.74);
                    const auto aim=glm::normalize(to-from);
                    double score=0.;
                    for (const auto& p:tile->plots) {
                        auto v=p.centre-from;
                        const double d=glm::length(v);
                        if (d<1. || d>680.) continue;
                        const double visible=glm::smoothstep(.75,.95,glm::dot(v,aim)/d);
                        score+=visible/(1.+.0017*d);
                    }
                    if (score<=best) continue;
                    best=score;
                    view=camera(view,plan,from,walk->height+2.94,to,walk->height+1.91,56.f);
                }
            }
            if (best>=85.) break;
            continue;
        }
        std::array<double,12> score{};
        for (const auto& plot:tile->plots) {
            const auto v=plot.centre-lake.centre;
            const double d=glm::length(v);
            if (d<1. || d>lake.reach()+300.) continue;
            const auto i=grid::floorMod(int(std::round(std::atan2(v.y,v.x)*6./std::numbers::pi)),12);
            const double weight=(walk ? 1. : .36)*(1.-.6*glm::smoothstep(lake.reach(),lake.reach()+240.,d));
            score[i]+=weight;
            score[(i+11)%12]+=.6*weight;
            score[(i+1)%12]+=.6*weight;
        }
        for (int i=0;i<12;++i) {
            if (score[i]<=best) continue;
            best=score[i];
            const auto direction=glm::dvec2(std::cos(i*std::numbers::pi/6.),std::sin(i*std::numbers::pi/6.));
            const auto from=lake.centre-direction*(.72*lake.half.y);
            const auto at=lake.centre+direction*(lake.reach()*.86);
            view=camera(view,plan,from,lake.surface+65.,at,lake.surface+11.,55.f);
        }
        if (walk && best>=120.) break;
    }
    return view;
}

inline View hillside(View view,const town::Plan& plan) {
    double best=0.;
    for (const auto& city:plan.metro().metros()) {
        const auto height=plan.island().ground(city.centre);
        if (best>1. && height<150.) continue;
        const auto tile=plan.layout(town::layoutAt(city.centre));
        if (!tile) continue;
        for (const auto& road:tile->streets.roads) {
            if (road.hood<=0 || road.sidewalk<1.45) continue;
            for (std::size_t k=1;k<road.pts.size();++k) {
                auto p=road.pts[k-1],q=road.pts[k];
                const double len=glm::distance(p,q);
                if (len<62.) continue;
                auto top=plan.island().ground(p),bottom=plan.island().ground(q);
                if (top<bottom) std::swap(p,q),std::swap(top,bottom);
                const double grade=(top-bottom)/len;
                if (grade<.038 || grade>.142) continue;
                const auto along=(q-p)/len;
                const auto eye=p+along*6.;
                double count=0.;
                for (const auto& plot:tile->plots)
                    if (town::segmentDistance(plot.centre,p,q)<29. && !plot.park) ++count;
                const double score=grade*std::min(count,16.)*(1.+.8*glm::smoothstep(100.,390.,top));
                if (score<=best) continue;
                best=score;
                view=camera(view,plan,eye,top+4.8,q,bottom+4.,62.f);
            }
        }
        if (best>=2.1) break;
    }
    return view;
}

inline View court(View view,const town::Plan& plan,bool aerial) {
    double best=0.;
    const bool free=std::string_view(view.name)=="district-free";
    for (const auto& city:plan.metro().metros()) {
        const auto tile=plan.layout(town::layoutAt(city.centre));
        if (!tile) continue;
        for (std::size_t owner=1;owner<tile->hoods.size();++owner) {
            const auto& h=tile->hoods[owner];
            if (!h.polygonSides) continue;
            const town::blocks::Polygon ring(h,plan.island().seed());
            if (free && !ring.scattered) continue;
            int shops=0,homes=0;
            for (std::size_t k=0;k<tile->plots.size();++k) {
                const auto& lot=tile->plots[k];
                if (lot.hood!=int(owner)) continue;
                if (!lot.park && lot.site==town::PublicSite::None) ++homes;
                if (!lot.cornerShop) continue;
                const auto cell=grid::cellAt(lot.centre.x,lot.centre.y);
                const auto buildings=gen::planCell(plan,cell);
                const auto match=std::find_if(buildings.begin(),buildings.end(),[&](const auto& p) {
                    return p.cornerShop && p.plot==-int(k)-2;
                });
                if (match==buildings.end()) continue;
                ++shops;
                if (aerial) continue;
                const auto axis=lot.front,right=lot.right();
                const auto setback=lot.size.y*.5+lot.verge;
                int wings=0;
                for (const auto& next:tile->plots)
                    if (next.hood==int(owner) && next.rowFloors && !next.cornerShop &&
                        glm::distance(lot.centre,next.centre)<32.) ++wings;
                const double score=4.*std::min(wings,4)+lot.verge-
                    2.5*std::abs(lot.rowFloors-4)-10.*town::slopeAt(plan.island(),lot.centre);
                if (score<=best) continue;
                const auto eye=lot.centre+axis*(setback+12.)+right*3.1;
                view=camera(view,plan,eye,plan.island().ground(eye)+4.8,lot.centre,match->base+6.6,61.f);
                best=score;
            }
            if (!aerial || !shops) continue;
            const double score=100.*shops+homes+28.*ring.count;
            if (score<=best) continue;
            const auto at=h.centre;
            const double level=plan.island().ground(at);
            const auto side=(ring.outer[0].gate-at);
            view=camera(view,plan,at+side*.88,level+h.centreReach*1.78,at,level+9.,62.f);
            best=score;
        }
        if (best>(aerial ? 685. : 28.)) break;
    }
    return view;
}

struct Area {
    int homes=0,hoods=0;
    bool old=false;
    glm::dvec2 point{},front{};
};

// Inspect occupied districts rather than aiming at the mathematical
// centre of a tile. Include an idle loading apron in the factory view.
inline glm::dvec2 street(const town::Plan& plan,glm::dvec2 centre,town::District use) {
    constexpr int n=town::kCellsPerLayoutSide;
    const auto key=town::layoutAt(centre);
    auto result=centre;
    double best=0.;
    for (int z=0;z<n;++z) for (int x=0;x<n;++x) {
        const grid::CellCoord cell{key.x*n+x,key.y*n+z};
        const auto origin=grid::cellOrigin(cell);
        const auto sites=gen::planCell(plan,cell);
        const auto wanted=[&](const gen::Placement& p) {
            using B=gen::BuildingType;
            if (use==town::District::Industrial) return p.type==B::Warehouse || p.type==B::Flex;
            if (use==town::District::InnerResidential) return p.apartments>0;
            return p.type==B::Villa || p.type==B::Victorian || p.type==B::RowHouse;
        };
        const auto count=std::count_if(sites.begin(),sites.end(),wanted);
        if (!count) continue;
        const auto inspect=[&](glm::dvec2 p,double bonus) {
            const double score=double(count)+bonus-glm::distance(p,centre)*.003;
            if (score>best) best=score,result=p;
        };
        for (const auto& p:sites) if (wanted(p)) inspect(origin+glm::dvec2(p.centre),0.);
        if (use!=town::District::Industrial) continue;
        const auto plots=plan.plotsAt(cell);
        for (const auto& ref:plots.plots)
            if (gen::brownfield::vacant(ref,sites))
                inspect(ref.plot->centre,16.+.06*std::min(ref.plot->size.x,ref.plot->size.y));
    }
    return result;
}

inline View wards(View view,const town::Plan& plan,std::string_view name) {
    using town::District;
    const auto home=plan.startCentre();
    const auto& layout=plan.metro();
    const auto* core=layout.tile(town::layoutAt(home));
    auto centre=home;
    const bool overview=name=="district-wards";
    if (!overview) {
        const auto use=name=="district-apartments" ? District::InnerResidential :
                       name=="district-factories" ? District::Industrial : District::Suburb;
        double score=-1.e9;
        std::uint64_t tie=0;
        for (const auto& [key,tile]:layout.districts()) {
            if (tile.use!=use) continue;
            const auto p=town::layoutCentre(tile.cell);
            const double quality=layout.builtCoverage(p)*100.+(core && tile.metro==core->metro ? 80. : 0.)-
                .002*glm::distance(p,home)-town::slopeAt(plan.island(),p)*100.;
            if (quality<score || (quality==score && key>=tie)) continue;
            score=quality;
            centre=p;
            tie=key;
        }
        if (score>-1.e9) centre=street(plan,centre,use);
    }
    const auto inward=glm::distance(centre,home)>100. ? glm::normalize(home-centre) : glm::dvec2(.6,-.8);
    const bool works=name=="district-factories";
    const auto eye=centre-inward*(overview ? 1540. : works ? 148. : 206.);
    const double level=plan.island().ground(centre);
    return camera(view,plan,eye,level+(overview ? 308. : works ? 72. : 91.),centre,level+6.,65.f);
}

inline View centre(View view,const town::Plan& plan) {
    const std::string_view kind(view.name);
    const bool heritage=kind=="district-heritage",jungle=kind=="district-jungle" || plan.frame().jungle(),desert=kind=="district-desert";
    double best=0.;
    for (const auto& city:plan.metro().metros()) {
        const auto tile=plan.layout(town::layoutAt(city.centre));
        if (!tile) continue;
        std::array<Area,17> areas{};
        for (std::size_t i=1;i<tile->hoods.size();++i) {
            const auto& hood=tile->hoods[i];
            if (heritage && (!hood.oldTown || hood.mediterranean)) continue;
            if (!heritage && !desert && hood.oldTown) continue;
            const int index=jungle ? 0 : hood.districtGroup;
            if (!jungle && !index) continue;
            auto& area=areas[index];
            ++area.hoods;
            area.old=hood.oldTown;
            area.front=hood.u();
        }
        for (const auto& lot:tile->plots) {
            if (lot.hood<=0 || lot.park || lot.square || lot.civic || lot.site!=town::PublicSite::None) continue;
            const auto& hood=tile->hoods[lot.hood];
            auto& area=areas[jungle ? 0 : hood.districtGroup];
            if (!area.hoods) continue;
            ++area.homes;
            area.point+=lot.centre;
        }
        for (const auto& area:areas) {
            if (area.homes<32) continue;
            const double score=area.homes+220.*area.hoods+(desert && area.old ? 1500. : 0.);
            if (score<=best) continue;
            const auto centre=area.point/double(area.homes);
            const double level=plan.island().ground(centre);
            const glm::dvec2 across(-area.front.y,area.front.x);
            const auto angle=.87*area.front+.49*across;
            const double reach=jungle ? 118. : desert ? 178. : heritage ? 247. : 330.;
            const double height=jungle ? 59. : desert ? 153. : heritage ? 255. : 435.;
            view=camera(view,plan,centre-angle*reach,level+height,centre,level+8.,59.f);
            best=score;
        }
        if (best>(heritage ? 2750. : desert ? 2280. : jungle ? 1240. : 3000.)) break;
    }
    return view;
}

inline View overpass(View view,const town::Plan& plan,bool below) {
    double best=-1.e12;
    const auto& metro=plan.metro();
    const auto& net=plan.roads();
    for (const auto& deck:net.viaducts) {
        const auto crossing=town::flyovers::crossing(plan,deck);
        if (!crossing) continue;
        const auto p=crossing->at;
        const auto tile=plan.layout(town::layoutAt(p));
        if (!tile) continue;
        const auto& street=metro.roads()[crossing->street];
        const auto& road=net.roads[deck.road];
        const auto low=glm::normalize(street.b-street.a);
        const auto high=town::interchange::Path(road).dir(crossing->arc);
        const auto use=metro.district(p);
        const bool works=use==town::District::Industrial,shops=use==town::District::Commercial;
        const double level=town::roadHeight(plan.island(),p);
        // An oblique shot can be blocked on every side of a busy city
        // crossing. Also look along the boulevard and along the high road.
        // Penalise obstructions without rejecting a whole city.
        constexpr double angles[]{.67,.36,1.45,.14,3.8,0.};
        for (int angle=0;angle<(below ? 1 : int(std::size(angles)));++angle)
        for (const double sign:{-1.,1.}) for (const double other:{-1.,1.}) {
            const auto across=glm::dvec2(-low.y,low.x);
            const auto offset=below ? sign*low*36.+across*(other*4.) :
                                     glm::normalize(sign*low+other*angles[angle]*high)*(angle>1 ? 114. : 139.);
            const auto axis=glm::normalize(offset);
            const double reach=glm::length(offset);
            double score=(works ? 125. : shops ? 64. : 10.)+road.width-angle*5.;
            for (const auto& lot:tile->plots) {
                if (lot.park || lot.square) continue;
                const auto rel=lot.centre-p;
                const double along=glm::dot(axis,rel),side=glm::length(rel-along*axis);
                const auto local=[&](glm::dvec2 d) {
                    return glm::dvec2(glm::dot(d,lot.right()),glm::dot(d,lot.front));
                };
                auto a=local(-rel),b=local(offset-rel);
                const auto half=lot.size*.5+3.;
                if (town::cropLine(a,b,-half,half)) score-=240.;
                if (along<0. && along>-350. && side<.72*(reach-along))
                    score+=1.-std::abs(along)*.002;
            }
            if (score<=best) continue;
            best=score;
            const auto from=p+offset;
            if (below) view=camera(view,plan,from,town::roadHeight(plan.island(),from)+2.25,
                                    p+high*(other*5.),level+4.4,68.f);
            else view=camera(view,plan,from,level+52.,p-axis*13.,level+3.7,57.f);
        }
    }
    return view;
}

}

inline View districtView(View view,const town::Plan& plan) {
    const std::string_view name(view.name);
    if (const auto p=districts::parcel(plan,name))
        return districts::camera(view,plan,p->from,p->height,p->to,p->aim,p->fov);
    if (name=="district-court" || name=="district-free" || name=="district-corner")
        return districts::court(view,plan,name!="district-corner");
    if (name=="district-lake" || name=="district-promenade") return districts::lakeside(view,plan,name=="district-promenade");
    if (name=="district-slope") return districts::hillside(view,plan);
    if (name=="district-wards" || name=="district-apartments" || name=="district-factories" || name=="district-suburb")
        return districts::wards(view,plan,name);
    if (name=="district-overpass" || name=="district-underpass")
        return districts::overpass(view,plan,name=="district-underpass");
    return districts::centre(view,plan);
}

}
