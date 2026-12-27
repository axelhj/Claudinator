#pragma once
#include "views.hpp"
#include "plan.hpp"
#include "gen/cell.hpp"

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
            if (std::string_view(v.name)=="forest-flight") {
                const auto offset=glm::normalize(eye-gate);
                const auto camera=gate+offset*3050.0;
                v.pos={float(camera.x),820.f,float(camera.y)};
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
