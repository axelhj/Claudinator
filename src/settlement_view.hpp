#pragma once
#include "views.hpp"
#include "workplace_view.hpp"
#include "regional_style.hpp"
#include "gen/parking.hpp"
#include "gen/airport_carts.hpp"
#include "gen/sandwich.hpp"
#include "gen/vegetation.hpp"
#include "gen/interior.hpp"
#include "gen/office_floor.hpp"
namespace views {
inline bool officeView(std::string_view name) {
    return name == "corporate" || name == "tower-deck" || name == "lift-steel" || name == "lift-lobby" || name == "office-open" || name == "office-shared";
}
inline void showOffice(Camera& camera, const gen::InteriorPlan& p, std::string_view name) {
    if (name == "corporate") {
        const auto& b = p.floors.front().bounds;
        const float sign = p.shaft->centre().x > p.stairs->centre().x ? -1.f : 1.f;
        camera.place(p.world({b.centre().x + sign * b.size().x * .34f, p.door.y + 1.62f, b.max.y - 1.15f}));
        camera.lookAt(p.world({p.shaft->centre().x, p.door.y + 2.84f, p.shaft->max.y}));
        return;
    }
    if (name == "tower-deck") {
        const auto& s = *p.stairs;
        const float h = p.floors.back().top;
        const float side = s.centre().x > p.shaft->centre().x ? 1.f : -1.f;
        camera.place(p.world({s.centre().x + side * 4.5f, h + 3.6f, s.min.y - 5.f}));
        camera.lookAt(p.world({s.centre().x, h + 1.1f, s.min.y + 1.f}));
        return;
    }
    if (name == "lift-steel") {
        const auto a = p.liftAt(0);
        camera.place(p.world(a + glm::vec3(-1.75f, 1.55f, 1.8f)));
        camera.lookAt(p.world(a + glm::vec3(.45f, 1.62f, -.96f)));
        return;
    }
    if (name == "lift-lobby") {
        camera.place(p.world({p.door.x - 1.f, p.door.y + 1.64f, p.door.z - 1.f}));
        camera.lookAt(p.world({p.shaft->centre().x, p.door.y + 1.6f, p.shaft->max.y}));
        return;
    }
    const auto core = gen::officeCore(p, 1);
    const auto b = p.floors[1].bounds;
    const float side = core.centre().x < b.centre().x ? 1.f : -1.f;
    const float x = (side > 0 ? core.max.x : core.min.x) + side;
    const float y = p.floors[1].base + 1.61f;
    camera.place(p.world({x, y, core.max.y + 1.24f}));
    camera.lookAt(p.world({x + side * (name == "office-open" ? 5.f : 2.f), y - .27f, core.min.y}));
}
inline View entranceView(View view, const town::Plan& plan) {
    auto at=view;
    const std::string_view name=view.name;
    std::optional<gen::InteriorPlan> nearest;
    double best = 1e9;
    const glm::dvec2 anchor(view.pos.x, view.pos.z);
    const auto centre = grid::cellAt(anchor.x, anchor.y);
    for (int z = -1; z <= 1; ++z)
        for (int x = -1; x <= 1; ++x) {
            const grid::CellCoord cell{centre.x + x, centre.z + z};
            for (const auto& building : gen::planCell(plan, cell)) {
                const bool house = building.type == gen::BuildingType::Victorian || building.type == gen::BuildingType::Villa;
                const bool office = building.type == gen::BuildingType::Office || building.type == gen::BuildingType::Loft;
                const bool tower = building.type == gen::BuildingType::HighRise;
                if (!(officeView(name) ? tower : name == "doorway" ? office : house)) continue;
                auto p = gen::interiorPlan(building, grid::cellOrigin(cell));
                if (!p || (officeView(name) && (!p->shaft || p->atrium || !p->switchback))) continue;
                if (officeView(name) && p->floors[1].bounds.size().x < 19.f) continue;
                if (name == "corporate" && p->floors.front().top < 7.f) continue;
                if (name == "tower-deck" && !p->roofParapet) continue;
                if (name.starts_with("office-") && gen::sharedOffice(*p, 1) != (name == "office-shared")) continue;
                if (name=="house-stairs" && (!p->stairs || !p->enclosed)) continue;
                const double d = glm::distance(anchor, glm::dvec2(p->origin.x, p->origin.z));
                if (d < best) nearest = std::move(p), best = d;
            }
        }
    if (nearest) {
        const auto pose = [&](float offset) {
            const auto p = nearest->world(nearest->door + glm::vec3(0, 1.65f, offset));
            return glm::vec3(float(p.x), float(p.y - plan.island().ground({p.x, p.z})), float(p.z));
        };
        at.pos = pose(1.35f), at.target = pose(-1.5f);
    }
    return at;
}
inline View settlementView(View v, const town::Plan& plan) {
    const std::string_view name=v.name;
    const auto& land=plan.island();
    const auto frame=[&](glm::dvec2 p,glm::dvec2 target,float h,float y) {
        v.pos={float(p.x),h,float(p.y)};
        v.target={float(target.x),y,float(target.y)};
        return v;
    };
    if (name=="costa-shore") {
        // Follow the warm coast from a real city to the waterline. The
        // regular beach and pier views are on the cooler side of the sea.
        const auto out=land.beachDir();
        const glm::dvec2 side(out.y,-out.x);
        for (const auto& city:plan.metro().metros()) {
            if (town::mediterraneanSun(plan,city.centre)<.95f) continue;
            const auto from=city.centre;
            double hi=0.;
            while (hi<120000. && land.ground(from+out*hi)>=0.) hi+=180.;
            if (hi<=0. || hi>=120000.) continue;
            double lo=hi-180.;
            for (int i=0;i<16;++i) {
                const double t=.5*(lo+hi);
                if (land.ground(from+out*t)<0.) hi=t; else lo=t;
            }
            const auto eye=from+out*(hi+23.), target=from+out*(hi+3.)+side*35.;
            if (land.ground(eye)>-1.) continue;
            return frame(eye,target,float(9.-land.ground(eye)),float(.4-land.ground(target)));
        }
    }
    if (name=="costa-capital" || name=="costa-village" || name=="costa-business") {
        for (const auto& city : plan.metro().metros()) {
            if (city.population<1000000 || town::mediterraneanSun(plan,city.centre)<.95f) continue;
            const auto p=city.centre;
            if (name=="costa-business" && city.centres.size()>1) {
                const auto centre=city.centres[1];
                return frame(centre+glm::dvec2(-730.,410.),centre,292.f,64.f);
            }
            if (name=="costa-capital") return frame(p+glm::dvec2(-820.,1150.),p,396.f,45.f);
            for (const auto& t : plan.towns()) {
                if (!t.continental || !t.village || glm::distance(t.centre,p)>52000.) continue;
                return frame(t.centre+glm::dvec2(235.,316.),t.centre,114.f,6.f);
            }
        }
    }
    if (name.starts_with("costa")) {
        for (const auto& city : plan.metro().metros()) {
            if (town::mediterraneanSun(plan,city.centre)<.5f) continue;
            const auto tile=plan.layout(town::layoutAt(city.centre));
            if (!tile) continue;
            for (const auto& plot : tile->plots) {
                using Site=town::PublicSite;
                if (plot.site!=Site::None) {
                    const auto p=plot.centre,f=plot.front,r=plot.right();
                    if (name=="costa-arena" && plot.site==Site::Arena) return frame(p+f*72.+r*39.,p,61,3);
                    if (name=="costa-mall" && plot.site==Site::Mall) return frame(p+f*plot.size.y*.61+r*4.,p,19,3);
                    if (name=="costa-plaza" && plot.site==Site::Plaza && plot.size.x>=40.) return frame(p+f*8.-r*7.,p,3.8f,2);
                    if (name=="costa-garden" && plot.site==Site::Garden) return frame(p+f*36.+r*22.,p,34,2);
                    if (name=="costa-paseo" && plot.site==Site::Paseo) return frame(p-r*plot.size.x*.42,p,2.1f,3.4f);
                    continue;
                }
                if (plot.hood<=0 || !(name=="costa-avenue" ? tile->hoods[plot.hood].avenue : tile->hoods[plot.hood].oldTown) ||
                    glm::dot(plot.front,glm::dvec2(.45,.3))<.32) continue;
                const auto curb=plot.centre+plot.front*(plot.size.y*.5+plot.verge);
                if ((name=="costa-street" || name=="costa-wide") && std::none_of(tile->streets.roads.begin(),tile->streets.roads.end(),
                        [&](const auto& road) {
                            if (road.hood!=plot.hood || road.width>5.1) return false;
                            for (std::size_t i=1;i<road.pts.size();++i)
                                if (town::segmentDistance(curb,road.pts[i-1],road.pts[i])<=road.halfCorridor()+.02 &&
                                    glm::distance((road.pts[i-1]+road.pts[i])*.5,curb)<12.) return true;
                            return false;
                        })) continue;
                const auto cell=grid::cellAt(plot.centre.x,plot.centre.y);
                for (const auto& b : gen::planCell(plan,cell)) {
                    if (b.plot!=-int(&plot-tile->plots.data())-2 || !b.mediterranean ||
                        b.type!=gen::BuildingType::Loft) continue;
                    const auto eye=plot.centre+plot.front*(plot.size.y*.5+4.4);
                    if (name=="costa-avenue") return frame(eye+plot.front*3.5,eye+plot.right()*33.-plot.front*5.,3,7);
                    if (name=="costa-street") return frame(eye,eye+plot.right()*27.-plot.front*2.,1.85f,6.f);
                    if (name=="costa-wide") return frame(eye-plot.right()*126.,eye,79.f,4.f);
                    return frame(eye+plot.right()*4.,plot.centre+plot.front*plot.size.y*.5,4.2f,6.6f);
                }
            }
        }
    }
    if (name=="pool" || name=="patio" || name=="terrace") {
        for (const auto& plot : plan.plots()) {
            if (plot.zone!=grid::Zone::Residential || plot.size.y<28. || plot.size.x<17.) continue;
            const auto cell=grid::cellAt(plot.centre.x,plot.centre.y);
            for (const auto& b : gen::planCell(plan,cell)) {
                if (b.plot!=int(&plot-plan.plots().data()) || !b.patio.present() ||
                    b.patio.pool!=(name=="pool") || (name!="pool" &&
                    (b.patio.bounds.size().x<7 || (b.seed%3==0)!=(name=="terrace")))) continue;
                const auto f=glm::dvec2(b.forward),s=glm::dvec2(f.y,-f.x);
                const auto c=b.patio.bounds.centre();
                const auto at=grid::cellOrigin(cell)+glm::dvec2(b.centre)+f*double(c.y)+s*double(c.x);
                return frame(at-f*(b.patio.pool ? 8. : 6.)-s*(b.patio.pool ? 1.5 : 4.2),at,b.patio.pool ? 6.2f : 3.3f,1.f);
            }
        }
    }
    if (name=="bench") {
        const auto cell = grid::cellAt(v.pos.x,v.pos.z);
        const auto objects = gen::plantCell(plan,cell,0);
        const auto origin = grid::cellOrigin(cell);
        double best = 1e9;
        for (const auto& group : objects.groups) {
            if (group.model!=gen::Model::Bench) continue;
            for (auto k=group.first; k<group.first+group.count; ++k) {
                const auto& b = objects.data[k];
                const auto p = origin + glm::dvec2(b.pos.x,b.pos.z);
                const double lift = b.pos.y - land.ground(p);
                if (lift<.2) continue;
                const double d = glm::distance(p,grid::kTownCentre);
                if (d>=best) continue;
                const glm::dvec2 f(std::sin(b.yaw),std::cos(b.yaw));
                const auto eye=p+f*2.15+glm::dvec2(f.y,-f.x)*1.76;
                v = frame(eye,p,float(b.pos.y+1.12-land.ground(eye)),float(lift+.47));
                best=d;
            }
        }
        return v;
    }
    if (name.starts_with("auto-")) {
        const auto model = name=="auto-classic" ? gen::Model::Executive : gen::Model::Sedan;
        for (int z=-1;z<=1;++z) for (int x=-1;x<=1;++x) {
            const grid::CellCoord cell{x,z};
            const auto cars=gen::parkCars(plan,cell,gen::planCell(plan,cell));
            for (const auto& c : cars) {
                if (c.model!=model) continue;
                const auto p=grid::cellOrigin(cell)+glm::dvec2(c.pos.x,c.pos.z);
                const glm::dvec2 forward(std::sin(c.yaw),std::cos(c.yaw));
                const auto eye=p+forward*(name=="auto-tail" ? -5.05 : 5.05)+glm::dvec2(forward.y,-forward.x)*2.25;
                return frame(eye,p,1.17f,.78f);
            }
        }
    }
    if (name=="port-cargo" || name=="port-cranes") for (const auto& h : plan.harbours()) if (h.cargo()) {
        const bool wide=name=="port-cargo";
        const auto eye=wide ? h.at(536.,497.) : h.at(174.,238.), aim=wide ? h.at(10.,-64.) : h.at(-45.,-8.);
        return frame(eye,aim,float((wide ? 238. : 82.)-land.ground(eye)),float((wide ? 12. : 23.)-land.ground(aim))); }
    if (name=="port-city") for (const auto& h : plan.harbours()) {
        if (glm::length(h.shore)>900000.) return frame(h.at(590.,870.),h.at(0.,-2100.),330.f,8.f);
    }
    if (name=="airport-counter" || name=="airport-carts") for (const auto& a:plan.airfields()) if (a.widebodyAirport()) {
        if (name=="airport-carts")
            return frame(a.at(gen::cart::kBays+2.55,a.apronTo()-10.35),a.at(gen::cart::kBays,a.apronTo()-6.),1.56f,.76f);
        const auto q=gen::towerCentre(a);
        return frame(a.at(q.x+.52,q.y-1.6),a.at(q.x,q.y+2.),1.69f,1.57f);
    }
    if (name=="airport-gate" || name=="base-gate") for (const auto& a : plan.airfields())
        if (name=="base-gate" ? a.military : town::largeAirport(a)) return frame(a.at(58.,a.apronTo()+19.),a.at(64.,a.apronTo()+8.),2.1f,1.8f);
    if (name=="port-terminal") for (const auto& a : plan.airfields()) {
        if (a.length>=3000.) return frame(a.at(58.,-14.),a.at(-14.,122.),32.f,7.f);
    }
    if (name=="runway-approach") {
        for (const auto& a:plan.airfields()) if (a.military)
            return frame(a.at(a.length*.5+1200.,500.),a.centre,320.f,3.f);
    }
    if (name=="distant-town" || name=="distant-airport") {
        glm::dvec2 p(0.);
        const auto farther = [&](glm::dvec2 q) { if (glm::length(q)>glm::length(p)) p=q; };
        if (name=="distant-town") {
            for (const auto& t : plan.towns()) if (t.village) farther(t.centre);
            return frame(p+glm::dvec2(-143,135),p,56.f,5.f);
        }
        for (const auto& a : plan.airfields()) farther(a.centre);
        return frame(p+glm::dvec2(520,540),p,220.f,5.f);
    }
    if (name=="villa-lawn" || name=="estate" || name=="grand-estate" || name=="grand-hall" || name.starts_with("landmark")) {
        const bool grand = name=="grand-estate" || name=="grand-hall";
        const bool tower = name.starts_with("landmark");
        for (const auto& plot : plan.plots()) {
            if (plot.size.x<(grand ? 84 : 34) || plot.size.y<34) continue;
            const auto cell = grid::cellAt(plot.centre.x,plot.centre.y);
            for (const auto& b : gen::planCell(plan,cell)) {
                if (b.plot!=int(&plot-plan.plots().data()) || b.fuel ||
                    b.type!=(tower ? gen::BuildingType::HighRise : gen::BuildingType::Villa)) continue;
                const auto size = b.footprint.size();
                if (size.x*size.y < (tower ? 1100.f : 300.f)) continue;
                if (!tower && grand != (size.x*size.y >= 1900.f)) continue;
                if (name=="villa-lawn") {
                    if (!b.mownLawn()) continue;
                    return frame(plot.centre+plot.front*(plot.size.y*.5+2.)+plot.right()*6.,plot.centre,3.8f,1.f);
                }
                if (name=="grand-hall") {
                    const auto hall = gen::interiorPlan(b,grid::cellOrigin(cell));
                    if (!hall) continue;
                    const auto door = hall->world(hall->door+glm::vec3(0,1.65f,1.35f));
                    const auto target = hall->world(hall->door+glm::vec3(0,1.65f,-1.5f));
                    const glm::dvec2 a(door.x,door.z), t(target.x,target.z);
                    return frame(a,t,float(door.y-land.ground(a)),float(target.y-land.ground(t)));
                }
                if (name=="landmark-range") {
                    const auto eye=plot.centre+plot.front*701.+plot.right()*147.;
                    return frame(eye,plot.centre,172.f,108.f);
                }
                const auto eye=plot.centre+plot.front*(tower?128.:grand?68.:36.)+plot.right()*(tower?81.:grand?-18.:13.);
                return frame(eye,plot.centre,tower?134.f:grand?21.f:9.f,tower?75.f:grand?4.f:3.f);
            }
        }
        return v;
    }
    if (name=="parcels") {

        const auto start=grid::cellAt(v.pos.x,v.pos.z);
        double best=0;
        for (int z=-8;z<=8;z+=2) for (int x=-8;x<=8;x+=2) {
            const grid::CellCoord cell{start.x+x,start.z+z};
            const auto at=grid::cellOrigin(cell)+grid::kCellSize*.5;
            if (!plan.farmland(at)) continue;
            double score=0;
            gen::forEachField(plan,cell,[&](const gen::CropField& f) {
                double area=0;
                for (std::size_t k=0;k<f.poly.size();++k) {
                    const auto a=f.poly[k]-at,b=f.poly[(k+1)%f.poly.size()]-at;
                    area+=a.x*b.y-b.x*a.y;
                }
                score+=std::sqrt(std::abs(area));
            });
            if (score>best) {
                best=score;
                v=frame(at+glm::dvec2(65.,280.),at,495.f,0.f);
            }
        }
        return v;
    }
    if (name=="loading-yard" || name=="front-walk") {
        const bool loading=name=="loading-yard";
        for (const auto& plot : plan.plots()) {
            if (plot.zone!=(loading ? grid::Zone::Industrial : grid::Zone::Residential)) continue;
            const auto cell=grid::cellAt(plot.centre.x,plot.centre.y);
            for (const auto& p : gen::planCell(plan,cell)) {
                if (loading ? !p.gatehouse() : p.fuel || p.walk.truck || p.walk.width<=0 || p.walk.gate.y-p.walk.start.y<3) continue;
                const auto c=grid::cellOrigin(cell)+glm::dvec2(p.centre);
                const auto eye=c+glm::dvec2(p.walk.at(1)+p.walk.front*(loading ? 12.f : 7.f)+p.walk.right()*5.f);
                return frame(eye,c,loading ? 11.f : 3.2f,loading ? 2.8f : 2.f);
            }
        }
        return v;
    }
    if (name=="fuel" || name=="sandwiches") {
        for (const auto& plot : plan.plots()) {
            if (plot.zone!=grid::Zone::Industrial && plot.zone!=grid::Zone::Office) continue;
            const auto cell=grid::cellAt(plot.centre.x,plot.centre.y);
            for (const auto& p : gen::planCell(plan,cell)) if (p.fuel) {
                const auto f=glm::dvec2(p.forward), s=glm::dvec2(f.y,-f.x);
                if (name=="sandwiches") {
                    const auto counter=gen::sandwichCounter(p);
                    const auto point=grid::cellOrigin(cell)+glm::dvec2(p.centre)+s*double(counter.x)+f*double(counter.z);
                    return frame(point+f*3.1+s*.47,point,1.66f,1.56f);
                }
                const auto pump=gen::pumpOrigin(p);
                const auto at=grid::cellOrigin(cell)+glm::dvec2(p.centre)+s*double(pump.x)+f*double(pump.z);
                return frame(at+f*15.+s*8.,at-f*4.,3.2f,2.2f);
            }
        }
    }
    if (name=="airport-city") {
        for (const auto& city : plan.metro().metros()) {
            if (glm::length(city.centre)<900000.) continue;
            const auto& airports=plan.airfields();
            const auto field=std::find_if(airports.begin(),airports.end(),[&](const auto& a) {
                return a.length<=town::kStripLength && glm::distance(a.centre,city.centre)<11000.;
            });
            if (field==airports.end()) continue;
            const auto dir=glm::normalize(city.centre-field->centre);
            return frame(field->centre-1350.*dir,city.centre,550.f,28.f);
        }
    }
    const std::size_t metro = name.starts_with("inland-") ? 1 : 0;
    if ((name=="outer-suburb" || name=="inland-city" || name=="inland-suburb") && plan.metro().metros().size()>metro) {
        const auto centre=plan.metro().metros()[metro].centre;
        if (name=="inland-city") return frame(centre+glm::dvec2(850.,1340.),centre,320.f,67.f);
        for (const auto& [key,tile] : plan.metro().districts()) {
            const auto p=town::layoutCentre(tile.cell);
            if (tile.metro!=metro || tile.use!=town::District::Suburb || glm::distance(centre,p)<10000.) continue;
            const auto layout = plan.layout(tile.cell);
            if (!layout || layout->plots.size() < 80) continue;
            const auto home = layout->plots[layout->plots.size()/2].centre;
            if (gen::planCell(plan,grid::cellAt(home.x,home.y)).empty()) continue;
            return frame(home+glm::normalize(home-centre)*255.,home,147.f,8.f);
        }
        return v;
    }
    double best=-1e9;
    glm::dvec2 target{}, eye{};
    for (const auto& village : plan.towns()) {
        if (!village.village) continue;
        const auto centre=village.centre;
        const auto delta=[&](glm::dvec2 d){return land.ground(centre+d)-land.ground(centre-d);};
        const auto slope=glm::dvec2(delta({135,0}),delta({0,135}));
        if (glm::length(slope)<1.) continue;
        const auto toward=glm::normalize(slope);
        double score=glm::length(slope);
        const glm::dvec2 side(-toward.y,toward.x);
        auto at=centre+(.76*side-.65*toward)*(name=="hillside-far" ? 650. : 189.);
        if (name=="waterfront") {
            if (village.continental) continue;
            double near=1e9;
            for (const auto& r : land.watershed().reaches()) {
                const double distance=glm::distance(centre,r.from.position)-r.from.halfWidth;
                const double cost=distance-std::min(180.,2.8*r.from.halfWidth);
                if (cost<near) near=cost,at=r.from.position;
            }
            score-=near*.65;
            const auto bank=glm::normalize(centre-at);
            at += glm::dvec2(-bank.y,bank.x)*120. - bank*82.;
        }
        if (score+55.<best) continue;
        const auto home=grid::cellAt(centre.x,centre.y);
        score+=std::min(55.,double(gen::planCell(plan,home).size())*2.);
        if (score>best) best=score,target=centre,eye=at;
    }
    if (name=="hillside-road") return frame(target,target+glm::normalize(target-eye)*50.,2.3f,1.9f);
    return frame(eye,target,name=="hillside-far" ? 125.f : name=="waterfront" ? 52.f : 32.f,6.f);
}
}
