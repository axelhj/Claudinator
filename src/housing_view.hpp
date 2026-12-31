#pragma once

#include "gen/cell.hpp"
#include "gen/garden.hpp"
#include "gen/interior.hpp"
#include "gen/occupants.hpp"
#include "views.hpp"

#include <algorithm>
#include <optional>

namespace views {

inline std::optional<View> housingView(View v,const town::Plan& plan) {
    const std::string_view name=v.name;
    const auto relative=[&](glm::dvec3 p) {
        return glm::vec3(p.x,p.y-plan.island().ground({p.x,p.z}),p.z);
    };
    const auto from=[&](glm::dvec3 origin,glm::dvec2 front,glm::dvec3 eye,glm::dvec3 target) {
        const auto point=[&](glm::dvec3 offset) {
            const auto p=glm::dvec2(front.y,-front.x)*offset.x+front*offset.z;
            return relative(origin+glm::dvec3(p.x,offset.y,p.y));
        };
        return View{v.name,point(eye),point(target),v.fov};
    };
    if (name.starts_with("police-") || name=="city-mast") {
        const town::Precinct* selected=nullptr;
        double best=1.e20;
        for (const auto& p:plan.precincts()) {
            if (p.headquarters==(name=="police-office")) continue;
            const auto distance=glm::distance(p.centre,plan.startCentre());
            const double priority=name=="police-garage" && !p.underground ? 1.e9 : 0.;
            if (distance+priority>=best) continue;
            best=distance+priority;
            selected=&p;
        }
        if (!selected) return v;
        const auto& p=*selected;
        if (name=="police-garage") return from(p.garage(),p.front,{-.62,1.81,5.7},{0,1.47,-1.});
        if (name=="police-roof") return from((p.pad(0)+p.pad(1))*.5,p.front,{12.,9.,14.},{0,.8,-1.});
        if (name=="city-mast") return from(p.door(),p.front,{-126.,121.,191.},{0,85.,-12.});
        if (name=="police-desk") return from(p.door(),p.front,{0,1.65,1.35},{0,1.65,-1.5});
        if (name=="police-office") return from(p.door(),p.front,{8.,3.2,12.},{2.,3.6,0});
        return from(p.door(),p.front,{9.,6.2,19.},{1.,7.8,0});
    }
    const bool row=name=="row-houses" || name=="row-door";
    const bool parking=name=="basement-parking";
    const bool retail=name=="apartment-shop" || name=="apartment-retail";
    const bool flats=retail || name=="apartment-hall" || name=="apartment-unit" || name=="apartment-lift";
    const bool planted=name.starts_with("planted-"),slope=name=="planted-slope";
    double bestSlope=-1.;
    if (!row && !parking && !flats && !planted) return {};
    std::vector<std::pair<double,std::uint64_t>> sites;
    for (const auto& [key,tile]:plan.metro().districts()) {
        if (row && tile.use!=town::District::InnerResidential && tile.use!=town::District::Suburb) continue;
        if (!row && tile.use!=town::District::InnerResidential && tile.use!=town::District::Downtown &&
            !(slope && (tile.use==town::District::Midtown || tile.use==town::District::Commercial))) continue;
        const auto p=town::layoutCentre(tile.cell);
        sites.emplace_back(glm::distance(p,plan.startCentre())-(slope ? 83000.*town::slopeAt(plan.island(),p) : 0.),key);
    }
    std::sort(sites.begin(),sites.end());
    constexpr int n=town::kCellsPerLayoutSide;
    if (sites.size()>32) sites.resize(32);
    for (const auto& item:sites) {
        if (slope && bestSlope>7.) break;
        const auto tile=plan.metro().districts().at(item.second).cell;
        for (int z=0;z<n;++z) for (int x=0;x<n;++x) {
            const grid::CellCoord cell{tile.x*n+x,tile.y*n+z};
            for (const auto& b:gen::planCell(plan,cell)) {
                if (!slope && b.entry.count>0) continue;
                if (planted) {
                    const auto court=gen::garden::plan(b);
                    if (court.count<2 || (!slope && bool(b.apartments)!=(name!="planted-office"))) continue;
                    if (!slope && (b.street!=gen::StreetLevel::Housing)!=(name=="planted-shop")) continue;
                    const auto f=glm::dvec2(b.forward);
                    const auto base=grid::cellOrigin(cell)+glm::dvec2(b.centre)+f*double(b.footprint.max.y);
                    const double gap=court.z-b.footprint.max.y;
                    if (slope) {
                        const auto right=glm::dvec2(f.y,-f.x);
                        const auto& land=plan.island();
                        const double across=land.ground(base+right*8.)-land.ground(base-right*8.);
                        const double score=5.1*std::abs(across)+1.4*b.entry.count+2.*bool(b.apartments);
                        if (score>bestSlope) {
                            bestSlope=score;
                            const double side=across>0. ? -1. : 1.;
                            v=from({base.x,b.base,base.y},f,{side*8.6,2.23,gap+7.82},{0.,.92,gap*.34});
                        }
                        continue;
                    }
                    return from({base.x,b.base,base.y},f,{-7.2,2.38,gap+8.8},{.6,1.71,gap*.3});
                }
                if (row && (b.type!=gen::BuildingType::RowHouse || b.row.floors<2 || !(b.partyWalls&2))) continue;
                if (flats && (!b.apartments || b.footprint.size().x<13.f || b.footprint.size().y<15.f)) continue;
                if (flats && (retail ? b.street!=gen::StreetLevel::Shops : b.street!=gen::StreetLevel::Housing)) continue;
                if (parking && (b.carport!=gen::Carport::Underground || gen::policeFacility(b.facility))) continue;
                const auto p=gen::interiorPlan(b,grid::cellOrigin(cell));
                if (!p) continue;
                if (name=="apartment-unit") {
                    const auto residents=gen::occupants(*p,0);
                    if (std::none_of(residents.begin(),residents.end(),[](auto& a){return a.seated();})) continue;
                }
                if (parking) {
                    const auto entry=p->world({b.drive.start.x,0.f,b.drive.start.y});
                    return from(entry,p->front,{-1.15,1.81,3.8},{0,.75,-2.});
                }
                const auto door=p->world(retail ? p->shopDoors.front().at : p->door);
                if (name=="apartment-retail")
                    return from(p->world(p->door),p->front,{6.2,2.4,11.},{0,3.8,0});
                if (name=="row-houses") return from(door,p->front,{-5.,3.44,12.},{5.,3.72,0});
                return from(door,p->front,{0,1.65,1.35},{0,1.65,-1.5});
            }
        }
    }
    return v;
}

inline bool showDwelling(Camera& camera,const gen::InteriorPlan& p,std::string_view name) {
    if (name=="police-desk" && p.stairs) {
        const float side=p.stairs->centre().x<0 ? 1.f : -1.f;
        camera.place(p.world(p.door+glm::vec3(-.72f*side,1.71f,-.79f)));
        camera.lookAt(p.world(p.door+glm::vec3(3.2f*side,1.37f,-3.04f)));
        return true;
    }
    if (name=="apartment-lift" && p.shaft) {
        const auto lift=p.liftAt(0);
        const float toward=p.shaft->centre().x<p.door.x ? 1.f : -1.f;
        camera.place(p.world(lift+glm::vec3(3.12f*toward,1.58f,.39f)));
        camera.lookAt(p.world(lift+glm::vec3(0,1.42f,0)));
        return true;
    }
    if (name=="apartment-shop" && !p.shopDoors.empty()) {
        const auto& d=p.shopDoors.front().at;
        camera.place(p.world(d+glm::vec3(0,1.64f,-.79f)));
        camera.lookAt(p.world(d+glm::vec3(.62f,1.27f,-4.f)));
        return true;
    }
    if (name=="apartment-unit" && p.residentialBlock) {
        const auto layout=gen::interiorLayout(p,0);
        for (const auto& actor:gen::occupants(p,0)) {
            if (!actor.seated()) continue;
            const auto at=actor.route.front();
            for (const auto& room:layout.rooms) {
                if (!room.unit || glm::clamp(at,room.bounds.min,room.bounds.max)!=at) continue;
                const auto area=room.bounds.inset(.31f);
                const auto side=glm::vec2(-actor.facing.y,actor.facing.x);
                const auto eye=glm::clamp(at+2.36f*actor.facing+side*1.04f,area.min,area.max);
                camera.place(p.world({eye.x,p.door.y+1.48f,eye.y}));
                camera.lookAt(p.world({at.x,p.door.y+1.04f,at.y}));
                return true;
            }
        }
        const auto room=std::find_if(layout.rooms.begin(),layout.rooms.end(),[](auto& r){
            return r.use==gen::RoomUse::Living;
        });
        if (room==layout.rooms.end()) return false;
        const auto mid=room->bounds.centre();
        const auto at=layout.units[room->unit-1].entry;
        camera.place(p.world({at.x,p.door.y+1.63f,at.y}));
        camera.lookAt(p.world({mid.x,p.door.y+1.32f,mid.y}));
        return true;
    }
    if (name=="apartment-hall" || name=="row-door") {
        camera.place(p.world(p.door+glm::vec3(-.35f,1.61f,-.72f)));
        camera.lookAt(p.world(p.door+glm::vec3(.39f,1.42f,-5.f)));
        return true;
    }
    return false;
}

}
