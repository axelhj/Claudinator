#pragma once

#include "study_capture.hpp"
#include <cstdio>
#include "vehicle.hpp"
#include "vehicle_draw.hpp"

namespace vehicle_lab {

// Run a handbrake turn on the riders street. Physics, contact traces and
// the volume renderer are the ones used during interactive driving.
template<class Shot>
bool skidSeries(glm::vec3 centre,bool burnout,const Shot& photograph,bool compareSurfaces=false) {
    phys::World world;
    gen::CellColliders block;
    block.cell={0,0};
    block.triangles={{0,12,0},{0,12,256},{256,12,0},{256,12,0},{0,12,256},{256,12,256}};
    world.addStatic(block);
    for (const auto model:{gen::Model::Saetta,gen::Model::SuperBike,gen::Model::FormulaRed}) {
        if (gen::isFormula(model) && !compareSurfaces) continue;
        const bool bike=gen::isBike(model);
        const auto spec=gen::carSpec(model);
        phys::Vehicle car(world,spec,centre+(burnout ? glm::vec3(0,.2f,0) : glm::vec3(bike ? 1.6f : 3.2f,.2f,-20.f)),0.f);
        fx::Particles effects;
        constexpr float dt=phys::World::kStep;
        const auto step=[&](phys::DriveInput input,bool record=false) {
            car.drive(input,dt);
            world.step();
            car.afterStep(record ? &effects : nullptr);
            effects.update({},burnout ? glm::vec2(.7f,-5.f) : glm::vec2(.45f,.12f),dt);
        };
        for (int i=0;i<60;++i) step({});
        const auto shot=[&](const char* name,glm::vec3 offset,glm::vec3 focus,float fov) {
            VehicleDraw d;
            d.model=model;
            d.rider=bike;
            d.paint={.93f,.054f,.013f};
            d.origin=car.precisePosition();
            d.joints[0]=car.body(1.f,d.origin);
            car.wheelJoints(d.joints[0],&d.joints[1]);
            d.sway=car.renderSway();
            d.steer=car.steering();
            d.speedKph=glm::length(car.velocity())*3.6f;
            return photograph(d,effects.all(),name,offset,focus,fov);
        };
        if (gen::isFormula(model)) {
            for (const bool dirt:{false,true}) {
                if (dirt) {
                    effects.clear();
                    car.teleport(centre+glm::vec3(0,.2f,60.f));
                    for (int i=0;i<60;++i) step({.asphalt=false});
                }
                for (int i=0;i<480;++i) step({.keys=true,.asphalt=!dirt,.burnout=true,.bareGround=dirt},true);
                if (!car.burningOut() || !shot(dirt ? "burnout-formula-dirt" : "burnout-formula-asphalt",
                    {-11.f,2.6f,1.5f},{0,2.7f,-3.f},43)) return false;
            }
            continue;
        }
        if (burnout) {
            const auto start=car.position();
            const auto forward=glm::vec3(car.body(1.f)[2]);
            if (bike) for (int i=0;i<34;++i) step({.keys=true,.burnout=true},true);
            float angle=0.f;
            for (int i=0;i<210 && angle<20.f;++i) {
                step({.steer=1.f,.keys=true,.burnout=true},true);
                const auto f=glm::vec3(car.body(1.f)[2]);
                angle=glm::degrees(std::atan2(forward.x*f.z-forward.z*f.x,glm::dot(forward,f)));
            }
            const auto offset=car.position()-start;
            std::printf("%s %.2f degrees, %.3f m, %.0f rpm\n",bike?"bike":"car",angle,
                        glm::length(glm::vec2(offset.x,offset.z)),car.rpm());
            if (!car.burningOut()) return false;
            const auto name=bike ? "burnout-bike-" : "burnout-car-";
            const float s=bike ? .58f : 1.f;
            const auto frame=[&](const char* id,glm::vec3 eye,float h,float fov) {
                return shot((std::string(name)+id).c_str(),eye*s,{0,h,0},fov);
            };
            if (!frame("tail",{2.8f,1.02f,-5.7f},.98f,39) ||
                !frame("street",{-4.8f,.78f,-3.3f},1.f,38) ||
                !frame("rim",{5.3f,1.5f,-3.05f},.9f,35) ||
                !frame("tower",{-2.45f,.48f,-3.65f},1.26f,54) ||
                !frame("profile",{-6.2f,1.5f,.2f},1.03f,34) ||
                !frame("light",{3.95f,.6f,4.4f},1.04f,35) ||
                !frame("side",{-4.5f,1.23f,4.32f},1.01f,37) ||
                !frame("low",{4.1f,.45f,-2.61f},1.37f,48) ||
                !frame("line",{-3.6f,.63f,-4.73f},.84f,40) ||
                !frame("turn",{-4.43f,1.66f,-3.18f},.63f,42) ||
                !frame("rush",{-5.26f,1.06f,2.77f},.84f,39)) return false;
            for (int i=0;i<540;++i) step({.keys=true,.burnout=true},true);
            if (!shot((std::string(name)+"sustained").c_str(),{-11.f,2.6f,1.5f},{0,2.7f,-3.f},43)) return false;
            continue;
        }
        world.bodies().SetLinearVelocity(car.id(),JPH::Vec3(0,0,26));
        for (int i=0;i<24;++i) step({});
        for (int i=0;i<38;++i) step({.steer=bike ? .14f : .91f,.handbrake=true},true);
        if (bike) {
            if (!shot("bike-lock",{-3.6f,1.08f,2.4f},{0,.8f,-.5f},34) ||
                !shot("bike-trace",{3.5f,3.8f,-7.f},{0,.4f,-1.f},38)) return false;
        } else {
            if (!shot("swing",{-3.6f,.87f,7.2f},{.4f,.55f,-2.f},35) ||
                !shot("street-side",{-5.26f,1.66f,1.2f},{.18f,.69f,-1.7f},38) ||
                !shot("tread",{3.05f,.74f,-5.7f},{0,.66f,-1.f},39) ||
                !shot("boulevard",{-6.2f,1.08f,6.1f},{0,1.08f,-2.36f},38) ||
                !shot("slide",{-5.6f,1.15f,5.7f},{0,.73f,-1.7f},33) ||
                !shot("rear-lock",{4.6f,1.05f,-4.f},{0,.67f,-1.85f},37)) return false;
            for (int i=0;i<19;++i) step({.steer=.91f,.handbrake=true},true);
            if (!shot("drift",{-4.8f,1.06f,6.f},{.45f,.7f,-1.7f},33) ||
                !shot("drift-air",{4.5f,9.f,-8.f},{1.f,0,-3.f},45)) return false;
            if (!shot("corner",{-5.54f,1.32f,2.1f},{.81f,.81f,-1.87f},39) ||
                !shot("rubber",{3.7f,1.5f,-5.1f},{.91f,.65f,-1.5f},41) ||
                !shot("escape",{-5.8f,2.43f,4.23f},{.67f,.55f,-2.14f},43)) return false;
            for (int i=0;i<80;++i) step({.brake=true},true);
            const auto overhead=[&](const char* name) {
                return shot(name,{5.f,12.f,-11.f},{3.f,0,-5.f},57);
            };
            if (!overhead("braking")) return false;
            // Keep the vehicle pose fixed to inspect the marks beneath the smoke.
            effects.update({},{},2.12f);
            if (!overhead("skidmarks")) return false;
        }
    }
    return true;
}

template<class View>
bool skidStudy(StudyCapture& lab,glm::vec3 centre,View view,bool burnout=false) {
    const bool success=skidSeries(centre,burnout,[&](const VehicleDraw& d,const auto& particles,
                                                   const char* name,glm::vec3 offset,glm::vec3 focus,float fov) {
        const auto p=glm::vec3(d.origin)-centre;
        lab.renderer.setVehicles({d},{},{},{},{},{},d.origin+glm::dvec3(offset));
        lab.renderer.setParticles(particles,lab.now);
        return lab.capture(view(p+offset,p+focus,fov),name,lab.now);
    },burnout);
    lab.renderer.setParticles({},lab.now);
    return success;
}

} // namespace vehicle_lab
