#pragma once

#include "facade_fire.hpp"
#include "gen/blast_facade.hpp"
#include "vehicle_stage.hpp"

namespace building_lab {
// --building-stage <dir> --view fire-highrise. The first shot keeps the
// clean mesh deliberately to exercise the frame before the new cell uploads.
inline bool facadeStudy(SDL_Window* window,const std::string& path,const char* shaders) {
    StudyCapture lab;
    if (!lab.init(window,path,shaders)) return false;
    lab.renderer.setDaylight(dayclock::at(375.));
    for (const bool tower:{true,false}) {
        gen::Placement p;
        p.type=tower ? gen::BuildingType::HighRise : gen::BuildingType::Victorian;
        p.lot={{-16,-15},{16,15}};
        p.centre={vehicle_lab::centre.x,vehicle_lab::centre.z};
        p.forward={0,1};
        p.base=vehicle_lab::centre.y;
        p.footing=p.base-.3f;
        p.seed=tower ? 43 : 42;
        p.footprint=gen::footprintOf(p.model());
        const auto plan=gen::interiorPlan(p,{});
        if (!plan || plan->floors.size()<=(tower ? 24u : 0u)) return false;
        const auto& floor=plan->floors[tower ? 24 : 0];
        const auto mid=floor.bounds.centre();
        const glm::vec3 at(mid.x,floor.base+1.6f,floor.bounds.max.y);
        const auto hit=plan->world(at);
        const auto camera=vehicle_lab::view(at+(tower ? glm::vec3(6,2.4,19) : glm::vec3(3,2.1,14)),at,50);
        fire::Scene fires;
        fx::Particles debris;
        std::vector<fx::Source> sources;
        std::vector<fire::FacadeLight> patches;
        const auto frame=[&](const char* label,double t,bool stale=false) {
            fires.update(t-fires.seconds(),hit,debris,sources);
            std::vector<Vertex> vertices;
            MeshBuilder m(vertices);
            const auto* damage=fires.state({},p.seed);
            if (damage && damage->ruined()) gen::drawRuin(m,p,*damage,0);
            else {
                gen::generateBuilding(m,p.model(),0);
                if (damage && !stale) {
                    gen::burnFacade(vertices,0,*damage);
                    gen::blastFacade(m,0,p,*damage,0);
                }
            }
            vehicle_lab::platform(lab,std::move(vertices),false,true);
            fire::facadeLights(patches,fires,hit);
            lab.renderer.setFacades(patches);
            const std::string prefix=tower ? "tower-" : "house-";
            return lab.capture(camera,prefix+label,lab.now+1.);
        };
        if (!frame("before",0.)) return false;
        fires.impact(p,{},glm::dvec2(hit.x,hit.z),tower ? 2.4f : 6.f,true,6.f,hit.y,
                     tower ? fire::Payload::Missile : fire::Payload::Napalm);
        if (tower && (!frame("impact",.01,true) || !frame("open",4.))) return false;
        if (!frame("smoke",12.) || !frame("red",34.) || !frame("hot",72.) ||
            !frame("vent",78.)) return false;
        if (!tower && !frame("after",7300.)) return false;
    }
    return true;
}
}
