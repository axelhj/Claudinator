#pragma once
#include "views.hpp"
#include "plan.hpp"
#include "gen/cell.hpp"
#include "gen/interior.hpp"
#include "stone_view.hpp"
#include "pond_view.hpp"
#include "pool_view.hpp"
#include "panorama_view.hpp"
#include "stream_view.hpp"
#include "meadow_view.hpp"
#include "remote_view.hpp"
#include "mountain_grade.hpp"
#include "lake_island_view.hpp"
#include "archipelago_view.hpp"

namespace views {
inline View beachVillageView(View v, const town::Plan& plan) {
    const auto& land=plan.island();
    double best=0.;
    for (const auto& h:plan.hoods()) {
        if (!h.seaside) continue;
        const auto tile=plan.layout(town::layoutAt(h.centre));
        if (!tile || tile->plots.empty()) continue;
        const auto coast=h.centre-h.u()*600.;
        const double score=double(tile->plots.size())+(land.shore(coast)<0. ? 50. : 0.);
        if (score<=best) continue;
        best=score;
        const auto eye=h.centre+h.u()*247.+h.v()*92.;
        v.pos={float(eye.x),float(land.ground(h.centre)+149.-land.ground(eye)),float(eye.y)};
        v.target={float(h.centre.x),2.f,float(h.centre.y)};
    }
    return best>0. ? v : ridgeCountryView(v,land);
}

inline View railBridgeView(View v, const town::Plan& plan) {
    const auto& rail=plan.railway();
    if (!rail.empty()) for (std::size_t r=0;r<plan.roads().roads.size();++r) {
        const auto& road=plan.roads().roads[r];
        if (road.slip || road.dirt || road.width<6.) continue;
        for (std::size_t k=1;k<road.pts.size();++k) {
            const auto start=road.pts[k-1], span=road.pts[k]-start;
            const auto len=glm::length(span);
            if (len<12. || glm::length(start)>24000.) continue;
            const auto direction=span/len;
            for (double d=0.;d<len;d+=3.) {
                const auto p=start+d*direction;
                const double s=rail.arcNear(p,1.6);
                if (s<0. || !rail.bridgeAt(s) || std::abs(glm::dot(rail.dir(s),direction))>.48) continue;
                const auto eye=p+(d>=len*.5 ? -17. : 17.)*direction;
                const auto y=town::surfaceHeight(plan.island(),plan.roads(),int(r),eye);
                if (rail.heightAt(s)>y+14.) continue;
                const auto target=rail.at(s+6.);
                v.pos={float(eye.x),float(y-plan.island().ground(eye)+1.85),float(eye.y)};
                v.target={float(target.x),float(rail.heightAt(s)-plan.island().ground(target)-2.5),float(target.y)};
                return v;
            }
        }
    }
    return v;
}

// Select actual generated roads and stretches of open water on this seed.
inline View hillside(View v,const town::Plan& plan) {
    const auto& land=plan.island();
    double best=-1.;
    for (const auto& road:plan.roads().roads) {
        if (!town::mountainRoad(road)) continue;
        const auto& p=road.pts;
        for (std::size_t k=9;k+10<p.size();k+=3) {
            const auto dir=glm::normalize(p[k+6]-p[k-6]);
            auto up=glm::dvec2(-dir.y,dir.x);
            if (land.ground(p[k]+up*56.)<land.ground(p[k]-up*56.)) up=-up;
            const double rise=land.ground(p[k]+up*160.)-land.ground(p[k]-up*160.);
            const double steep=land.ground(p[k]+up*35.)-land.ground(p[k]-up*35.);
            const double bend=town::segmentDistance(p[k],p[k-9],p[k+9]);
            const double height=land.ground(p[k]);
            const double score=rise+2.*steep+.043*height+2.6*bend;
            if (score<=best) continue;
            const auto eye=p[k]-up*207.-dir*155.;
            const double high=height+102.;
            if (land.ground(eye)+32.>high) continue;
            v.pos={float(eye.x),float(high-land.ground(eye)),float(eye.y)};
            v.target={float(p[k].x),14.f,float(p[k].y)};
            best=score;
        }
    }
    return best>0. ? v : ridgeCountryView(v,land);
}

inline View headlands(View v,const town::Plan& plan) {
    const auto& land=plan.island();
    double best=-1.;
    const glm::dvec2 dx(75.,0.),dz(0.,75.);
    for (int j=-105;j<=105;++j) for (int i=-135;i<=135;++i) {
        const glm::dvec2 p(11450.*i,11450.*j);
        if (glm::length(p)<315000.) continue;
        const double d=land.shore(p);
        if (d<65. || d>630. || land.ground(p)<40.) continue;
        const glm::dvec2 gradient(land.shore(p+dx)-land.shore(p-dx),land.shore(p+dz)-land.shore(p-dz));
        if (glm::length(gradient)<32.) continue;
        const auto inland=glm::normalize(gradient),side=glm::dvec2(-inland.y,inland.x);
        const auto eye=p-inland*(d+286.)-side*715.;
        if (land.shore(eye)>-110.) continue;
        const double rise=land.ground(p+inland*510.);
        const double score=land.ground(p)/d*200.+.38*rise+land.ground(p+side*530.);
        if (score<=best) continue;
        v.pos={float(eye.x),float(149.-land.ground(eye)),float(eye.y)};
        v.target={float(p.x),float(86.-land.ground(p)),float(p.y)};
        best=score;
    }
    return best>0. ? v : ridgeCountryView(v,land);
}

inline bool siteCamera(std::string_view name) {
    return name.starts_with("treeline-") || name.starts_with("summit-") || name.starts_with("boardwalk") || name=="remote-field" || name=="woodland-stream" || name=="stream-bank" || name=="lake-meadow" ||
           name=="lake-island" || name=="mountain-lake" || name=="coastal-range" || name=="high-traverse" ||
           name=="county-drive" || name=="beach-village" || name=="roof-entry" || name=="foundation" || name=="railbridge" ||
           name.starts_with("pool-") || name.starts_with("stone-") || name=="city-pond" || name=="archipelago" || name.starts_with("island-");
}

inline View siteView(View v, const town::Plan& plan) {
    const std::string_view name(v.name);
    if (name=="woodland-stream" || name=="stream-bank") return streamView(v,plan);
    if (name=="remote-field") return remoteField(v,plan);
    if (name=="lake-meadow") return meadowView(v,plan);
    if (name=="coastal-range") return headlands(v,plan);
    if (name=="high-traverse") return hillside(v,plan);
    if (name.starts_with("treeline-") || name.starts_with("summit-")) return panorama(v,plan);
    if (name=="mountain-lake" || name=="lake-island") return lakeIslandView(v,plan);
    if (name=="county-drive") {
        const auto centre=plan.island().mainCentre()-plan.island().beachDir()*215000.;
        const auto roads=plan.countryRoads(centre-12500.,centre+12500.);
        double best=-1.;
        for (const auto& ref:roads.roads) {
            const auto& road=*ref.road;
            if (road.deadEnd || road.dirt || road.width<5.55 || road.width>6.65 || road.pts.size()<60) continue;
            const auto& path=road.pts;
            for (std::size_t k=12;k+55<path.size();k+=4) {
                const auto a=path[k],b=path[k+48],p=path[k+24];
                const auto d=b-a;
                if (glm::length(d)<440. || glm::length(d)>640.) continue;
                double left=0.,right=0.,turn=0.;
                const auto n=glm::normalize(glm::dvec2(-d.y,d.x));
                for (std::size_t j=k;j<=k+48;++j) {
                    const double offset=glm::dot(path[j]-a,n);
                    left=std::min(left,offset);
                    right=std::max(right,offset);
                    const auto in=glm::normalize(path[j]-path[j-1]), out=glm::normalize(path[j+1]-path[j]);
                    turn+=std::abs(in.x*out.y-in.y*out.x);
                }
                const double score=std::min(-left,right)+.15*(right-left)+8.*turn;
                if (score<=best) continue;
                const auto eye=p+n*151.-glm::normalize(d)*64.;
                v.pos={float(eye.x),float(287.+plan.island().ground(p)-plan.island().ground(eye)),float(eye.y)};
                v.target={float(p.x),0,float(p.y)};
                best=score;
            }
        }
        if (best>=0.) return v;
    }
    if (name=="archipelago" || name.starts_with("island-")) return archipelago(v,plan);
    if (name.starts_with("pool-")) return poolCamera(v,plan);
    if (name.starts_with("stone-")) return stoneQuarter(v,plan);
    if (name.starts_with("boardwalk")) return boardwalkView(v,plan);
    if (name=="city-pond") return pondView(v,plan);
    if (name=="beach-village") return beachVillageView(v,plan);
    if (name=="railbridge") return railBridgeView(v,plan);
    const auto above=[&](glm::dvec3 p) {
        return glm::vec3(p.x,p.y-plan.island().ground({p.x,p.z}),p.z);
    };
    float best=1.2f;
    for (int z=-5; z<5; ++z) for (int x=-6; x<=1; ++x) {
        const grid::CellCoord cell{x,z};
        for (const auto& b:gen::planCell(plan,cell)) {
            const bool roof=name=="roof-entry";
            if (roof ? b.type!=gen::BuildingType::Office :
                (b.type!=gen::BuildingType::Villa || b.base-b.footing<=best)) continue;
            const auto p=gen::interiorPlan(b,grid::cellOrigin(cell));
            if (!p) continue;
            if (roof) {
                if (!p->stairs || !p->roofParapet || p->switchback) continue;
                const auto x0=p->stairs->centre().x, z0=p->stairs->max.y, y=p->floors.back().top;
                v.pos=above(p->world({x0-.28f,y+1.52f,z0+2.35f}));
                v.target=above(p->world({x0,y+.53f,z0-1.6f}));
                return v;
            }
            const auto& box=p->floors.front().bounds;
            for (float side : {box.min.x,box.max.x}) {
                const auto eye=p->world({side,.2f,box.max.y+7.f});
                const auto h=plan.island().ground({eye.x,eye.z});
                if (eye.y<h+.4 || eye.y>h+3.) continue;
                v.pos=above(eye);
                v.target=above(p->world({box.centre().x,.46f,box.max.y}));
                best=b.base-b.footing;
            }
        }
    }
    return best>1.2f ? v : ridgeCountryView(v,plan.island());
}

inline View lakeCottageView(View view, const town::Plan& plan) {
    const auto& lake = plan.lake();
    if (!lake) return ridgeCountryView(view,plan.island());
    const auto lo = lake->lo-gen::kBankReach, hi = lake->hi+gen::kBankReach;
    const auto first = grid::cellAt(lo.x,lo.y), last = grid::cellAt(hi.x,hi.y);
    for (int z=first.z; z<=last.z; ++z) for (int x=first.x; x<=last.x; ++x) {
        const grid::CellCoord cell{x,z};
        for (const auto& p : gen::planCell(plan,cell)) {
            if (!p.cottage) continue;
            const auto at = grid::cellOrigin(cell)+glm::dvec2(p.centre);
            const glm::dvec2 front(p.forward), right(p.walk.right());
            const auto above = [&](glm::dvec2 q, double h) {
                return glm::vec3(float(q.x),float(h-plan.island().ground(q)),float(q.y));
            };
            if (std::string_view(view.name) == "lake-cottage-high") {
                const double shore = p.walk.gate.y;
                view.pos = above(at+front*(shore+20.)-right*5.,p.base+17.+shore*.72);
                view.target = above(at+front*(shore*.58),p.base);
            } else {
                view.pos = above(at+front*16.+right*3.,p.base+2.6);
                view.target = above(at,p.base+2.4);
            }
            return view;
        }
    }
    return lakeCountryView(view,plan.island(),lake);
}

inline View interchange(View v, const town::Plan& plan) {
    const auto& net=plan.roads();
    for (const auto& deck : net.viaducts) {
        if (!deck.crossing || deck.under.size()!=1) continue;
        const auto& h=net.roads[deck.road];
        double at=0.;
        for (std::size_t j=1;j<h.pts.size();++j) {
            const auto delta=h.pts[j]-h.pts[j-1];
            const double len=glm::length(delta);
            at+=len;
            if (at<deck.under.front() || len<.01) continue;
            const auto d=delta/len, p=h.pts[j]-d*(at-deck.under.front());
            for (const auto& ramp : net.roads) {
                if (!ramp.slip) continue;
                auto q=ramp.pts.front();
                if (glm::distance(q,p)>110.) q=ramp.pts.back();
                if (glm::distance(q,p)>110.) continue;
                const auto eye=std::string_view(v.name)=="underpass" ? p+(q-p)*.67 : p+(q-p)*2.1+d*86.;
                v.pos={float(eye.x),std::string_view(v.name)=="underpass"?2.7f:237.f,float(eye.y)};
                v.target={float(p.x),4.f,float(p.y)};
                return v;
            }
            break;
        }
    }
    return ridgeCountryView(v,plan.island());
}

inline View intercityRoad(View v, const town::Plan& plan, bool aerial) {
    const auto& land = plan.island();
    for (const auto& road : plan.roads().roads) {
        if (!road.intercity || road.pts.size() < 12 || glm::length(road.pts.front()) < 830000.0) continue;
        const auto i = road.pts.size() / 2;
        const auto gate = road.pts[i];
        if (!plan.farmland(gate) || plan.onAirfield(gate, 3000.0)) continue;
        const auto along = glm::normalize(road.pts[i + 1] - gate);
        const auto side = glm::dvec2(-along.y, along.x);
        const auto eye = aerial ? gate - along * 860.0 + side * 390.0 : gate + side * 2.4;
        const auto aim = gate + along * (aerial ? 370.0 : 90.0);
        const double above = road.gradeAt(town::arcLength(road, gate)) - land.ground(eye);
        v.pos = {float(eye.x), aerial ? 790.0f : float(above + 2.0), float(eye.y)};
        v.target = {float(aim.x), 0.6f, float(aim.y)};
        return v;
    }
    return ridgeCountryView(v, land);
}

inline View countryLane(View v, const town::Plan& plan) {
    const auto& land = plan.island();
    const auto base = town::layoutAt(land.mainCentre() - land.beachDir() * 215000.0);
    for (int z = -4; z <= 4; ++z) {
        for (int x = -4; x <= 4; ++x) {
            const auto cell = base + glm::ivec2(x, z);
            if (town::settlementDistrict(plan, cell) != town::District::Rural) continue;
            const auto tile = plan.layout(cell);
            if (!tile || tile->plots.size() < 7) continue;
            if (std::string_view(v.name) == "county-village") {
                if (tile->plots.size() < 32 || !tile->hoods.front().village) continue;
                const auto p = tile->hoods.front().centre;
                v.pos = {float(p.x + 185.0), 175.0f, float(p.y - 185.0)};
                v.target = {float(p.x), 2.0f, float(p.y)};
                return v;
            }
            const auto& plot = tile->plots[tile->plots.size() / 2];
            const auto gate = plot.centre + plot.front * (0.5 * plot.size.y + plot.verge + 3.0);
            const auto eye = gate - plot.right() * 53.0;
            const auto flight=std::string_view(v.name);
            if (flight.starts_with("forest-flight")) {
                // Keep the gate the same size while the camera retreats
                // through the last full trees into the shaded canopy.
                const auto offset=glm::normalize(eye-gate);
                const auto distance=flight.ends_with("middle") ? 3650. : flight.ends_with("edge") ? 4360. :
                                    flight.ends_with("far") ? 5730. : 3050.;
                const auto camera=gate+offset*distance;
                const auto start=gate+offset*3050.;
                const auto factor=distance/3050.;
                const auto target=land.ground(gate);
                const auto h=target+(land.ground(start)+820.-target)*factor;
                v.fov=float(glm::degrees(2.*std::atan(std::tan(glm::radians(11.))/factor)));
                v.pos={float(camera.x),float(h-land.ground(camera)),float(camera.y)};
                v.target={float(gate.x),0.f,float(gate.y)};
                return v;
            }
            v.pos = {float(eye.x), 16.0f, float(eye.y)};
            v.target = {float(gate.x), 2.0f, float(gate.y)};
            return v;
        }
    }
    return ridgeCountryView(v, land);
}

}
