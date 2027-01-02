#pragma once

#include "armoury_view.hpp"
#include "gen/city_meadow.hpp"
#include "district_view.hpp"
#include "borough_view.hpp"
#include "province_view.hpp"
#include "formula_view.hpp"
#include "express_view.hpp"
#include "ridge_view.hpp"
#include "transport_view.hpp"
#include "urban_view.hpp"
#include "woodland_view.hpp"

namespace views {

inline std::optional<View> surveySiteView(View view,const town::Plan& plan) {
    const std::string_view name=view.name;
    if (name=="alpine-crest" || name=="alpine-village" || name=="coastal-route") {
        const bool crest=name=="alpine-crest",village=name=="alpine-village";
        const glm::dvec2 at=crest ? glm::dvec2(-3891919.,4276612.) :
                             village ? glm::dvec2(1983624.9,-475692.5) : glm::dvec2(-1154299.24,-781401.62);
        const auto eye=at+glm::dvec2(0.,crest ? -10200. : village ? -1700. : -540.);
        view.pos={eye.x,(crest ? 10100. : village ? 2600. : 450.)+plan.island().ground(at)-plan.island().ground(eye),eye.y};
        view.target={at.x,crest ? 500.f : 0.f,at.y};
        return view;
    }
    if (name=="old-grid") {
        for (const auto& city:plan.metro().metros()) {
            if (!city.areas.empty() || town::province::cell(city.centre)!=plan.frame().province) continue;
            const auto eye=city.centre+glm::dvec2(-1150.,-1630.);
            view.pos={eye.x,2740.,eye.y};
            view.target={city.centre.x,0.f,city.centre.y};
            return view;
        }
    }
    if (name=="coastal-village" || name=="coastal-town" || name=="coastal-city") {
        const auto& walks=plan.waterfronts();
        for (unsigned id=0;id<walks.size();++id) if (const auto* walk=walks.ocean(id);walk && walk->boulevard()) {
            const auto& s=walk->ring[walk->ring.size()/2];
            if (town::province::cell(s.at)!=plan.frame().province) continue;
            const auto axis=glm::dvec2(-s.outward.y,s.outward.x);
            if (name=="coastal-city") {
                const auto eye=s.edge(-354.)-axis*380.,focus=s.edge(194.);
                view.pos={eye.x,254.-plan.island().ground(eye),eye.y};
                view.target={focus.x,23.-plan.island().ground(focus),focus.y};
                return view;
            }
            const bool high=name=="coastal-town";
            const auto eye=s.edge(high ? -118. : -48.)+axis*(high ? -154. : -84.);
            const auto focus=s.edge(high ? 36. : 6.);
            view.pos={eye.x,(high ? 77. : 28.)-plan.island().ground(eye),eye.y};
            view.target={focus.x,walk->height+3.-plan.island().ground(focus),focus.y};
            return view;
        }
    }
    if (name=="coastal-walk") {
        const auto& walks=plan.waterfronts();
        for (unsigned id=0;id<walks.size();++id) if (const auto* walk=walks.ocean(id)) {
            const auto& s=walk->ring[walk->ring.size()/2];
            if (walk->boulevard()) continue;
            const auto eye=s.edge(-88.)+glm::dvec2(s.outward.y,-s.outward.x)*85.;
            view.pos={eye.x,49.-plan.island().ground(eye),eye.y};
            const auto target=s.edge(24.);
            view.target={target.x,walk->height-plan.island().ground(target),target.y};
            return view;
        }
    }
    if (name.starts_with("valley-") || name.starts_with("strait-")) {
        for (auto v:{&view.pos,&view.target}) v->y-=float(plan.island().ground({v->x,v->z}));
        return view;
    }
    if (name=="bank-join" || name=="bank-end") {
        const glm::dvec2 node(-3824822.2,3837796.5),along(.889,-.458),side(-along.y,along.x);
        const bool overhead=name=="bank-join";
        const auto eye=overhead ? node-along*35.+side*25. : node-along*7.+side*13.4;
        const auto target=overhead ? node : node+side*11.4;
        const auto& land=plan.island();
        view.pos={eye.x,overhead ? 40. : 1.53,eye.y};
        view.target={target.x,land.ground(node)-land.ground(target),target.y};
        return view;
    }
    if (name.starts_with("greenway-")) {
        const glm::dvec2 p(-3859840.,4032640.);
        const auto point=[&](glm::dvec2 at,double h) {
            return glm::vec3(at.x,h,at.y);
        };
        const auto h=std::max(42.,150.1-plan.island().ground(p));
        view.pos=point(p,h);
        view.target=point(p+glm::dvec2(2.49,-.692)*h,1.8);
        if (name=="greenway-gap") return view;
        if (name=="greenway-path" || name=="greenway-angle") {
            const auto* park=plan.metroPark(town::layoutAt({-3859537.5,4029505.5}));
            if (!park) return view;
            const auto side=glm::dvec2(-park->along.y,park->along.x);
            const auto at=park->centre+park->along*(park->radius.x*.29);
            const auto eye=at-park->along*5.+side*(name=="greenway-angle" ? 1.53 : -.5);
            view.pos=point(eye,2.4);
            view.target=point(at,0.);
            return view;
        }
        if (name=="greenway-landing") {
            const glm::dvec2 at(-3857569.1,4029933.5);
            view.pos=point(at+glm::dvec2(4.,-5.),14.);
            view.target=point(at+glm::dvec2(2.,0.),0.);
            return view;
        }
        if (name=="greenway-motorway") {
            const glm::dvec2 at(-3857547.85,4029897.79);
            view.pos=point(at+glm::dvec2(57.,17.),36.);
            view.target=point(at,3.);
            return view;
        }
        if (name=="greenway-road" || name=="greenway-rail") {
            const bool rail=name=="greenway-rail";
            const auto cell=rail ? grid::CellCoord{-8272,18506} : grid::CellCoord{-15087,15732};
            const auto park=gen::greenway::survey(plan,cell);
            if (!park.bridge) return view;
            const auto& b=*park.bridge;
            const glm::dvec2 side(-b.axis.y,b.axis.x);
            // Frame the kerbs at both ends, including the longer rail approaches.
            const auto target=b.centre+(rail ? b.axis*10. : side*6.);
            const auto eye=target+side*(rail ? 55. : 23.);
            view.pos=point(eye,b.deck+(rail ? 124. : 42.)-plan.island().ground(eye));
            view.target=point(target,b.deck-3.-plan.island().ground(target));
            return view;
        }
        if (name=="greenway-ponds") {
            double nearest=1.e30;
            for (const auto& park:plan.parks()) {
                const auto distance=glm::distance(p,park.centre);
                if (distance>=nearest) continue;
                const auto ponds=plan.island().ponds().all();
                if (std::count_if(ponds.begin(),ponds.end(),[&](const auto& lake) {
                        return park.coverage(lake.centre)>.5f;
                    })<2) continue;
                nearest=distance;
                const glm::dvec2 side(-park.along.y,park.along.x);
                view.pos=point(park.centre+side*park.radius.y,park.radius.y*1.12);
                view.target=point(park.centre,0.);
            }
            return view;
        }
        const auto centre=grid::cellAt(p.x,p.y);
        gen::greenway::Walk best{};
        const bool gate=name=="greenway-junction";
        const bool parking=name=="greenway-parking";
        const int radius=gate || parking ? 2 : 1;
        double score=-1.e6;
        for (int j=-radius;j<=radius;++j) for (int i=-radius;i<=radius;++i) {
            const grid::CellCoord cell{centre.x+i,centre.z+j};
            const auto park=gen::greenway::survey(plan,cell);
            if (parking) {
                if (!park.parking) continue;
                const auto& lot=*park.parking;
                const auto value=-glm::distance(p,lot.centre);
                if (value>score) {
                    score=value;
                    view.pos=point(lot.centre-lot.front*24.+lot.right()*31.,58.);
                    view.target=point(lot.centre+lot.front*8.,0.);
                }
                continue;
            }
            for (const auto& w:park.paths) {
                if (w.sidewalk!=gate || (!gate && w.id%4==0)) continue;
                const auto q=(w.to+w.from)*.5;
                const double sq=glm::distance(w.from,w.to)-.09*glm::distance(p,q)+2.*park.paths.size();
                if (sq>score) best=w,score=sq;
            }
        }
        if (parking || score< -1.e5) return view;
        const auto axis=glm::normalize(best.to-best.from),side=glm::dvec2(-axis.y,axis.x);
        const auto mid=(best.to+best.from)*.5;
        if (gate) {
            view.pos=point(best.to-axis*13.+side*1.2,9.3);
            view.target=point(best.to-axis*.7,.35);
        } else if (name=="greenway-ride") {
            view.pos=point(mid-axis*19.,1.77);
            view.target=point(mid+axis*24.,1.55);
        } else {
            view.pos=point(mid-axis*82.+side*45.,66.);
            view.target=point(mid+axis*10.,0.);
        }
        return view;
    }
    if (name.starts_with("abandoned-")) {
        const auto sites=town::abandoned::sites(plan);
        if (sites.empty()) return std::nullopt;
        const auto& a=*std::min_element(sites.begin(),sites.end(),[&](const auto& x,const auto& y) {
            return glm::distance(x.centre,plan.startCentre())<glm::distance(y.centre,plan.startCentre());
        });
        const auto at=[&](double u,double v,double h) {
            const auto p=glm::dvec2(glm::vec2(a.at(u,v)));
            return glm::vec3(p.x,a.stand().y+h-plan.island().ground(p),p.y);
        };
        if (name=="abandoned-strip") {
            view.pos=at(-391.,161.,174.);
            view.target=at(-84.,0.,0.);
        } else if (name=="abandoned-wing") {
            view.pos=at(-319.,-43.,6.);
            view.target=at(a.bay,-4.,5.3);
        } else if (name=="abandoned-bay") {
            view.pos=at(a.bay-12.,-14.5,2.4);
            view.target=at(a.bay+3.,0.,3.49);
        } else {
            view.pos=at(a.bay+48.,-9.,2.15);
            view.target=at(a.bay+12.,0.,5.4);
        }
        return view;
    }
    if (name.starts_with("express-")) return expressView(view,plan);
    if (name.starts_with("gun-")) return armouryView(view,plan);
    if (name.starts_with("formula-")) return formulaView(view,plan);
    if (name=="ridge-highway" || name=="ridge-pier" || name=="ridge-shoulder") return ridgePassView(view,plan);
    if (name=="bearing-road" || name=="bearing-joint") return ridgePassView(view,plan);
    if (name=="ridge-summit" || name=="ridge-viaduct" || name=="ridge-cut") return ridgePassView(view,plan);
    if (name.starts_with("wood-")) return woodland(view,plan);
    if (name.starts_with("hedge-")) return gardenHedge(view,plan);
    if (name.starts_with("district-borough")) return boroughView(view,plan);
    if (name.starts_with("district-") && name!="district-survey") return districtView(view,plan);
    if (name=="river-basin" || name=="headwaters") return basinView(view,plan);
    if (name=="market-square" || name=="campus" || name=="road-services") return provinceView(view,plan);
    if (name.starts_with("market-") || name.starts_with("square-") || name.starts_with("apartment"))
        return townStreet(view,plan);
    return transportView(view,plan);
}
}
