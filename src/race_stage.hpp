#pragma once

#include "driver_pose.hpp"
#include "gen/formula.hpp"
#include "gen/parking.hpp"
#include "options.hpp"
#include "photo_views.hpp"
#include "skid_stage.hpp"

namespace vehicle_lab {
// Once the city is resident, photograph the same simulation tick from
// several angles. Map the flat contact patch onto a level city straight.
inline bool streetRace(SDL_Window* window,Renderer& renderer,Game& game,const Options& opt,double now) {
    const auto& path=opt.shot;
    using M=gen::Model;
    const auto road=views::cityStraight(game.world.plan(),opt.view);
    if (!road) return false;
    // Clear just the kerb spaces next to the grid, using the same slots
    // hidden in play when the driver takes a parked vehicle.
    const auto& plan=game.world.plan();
    const auto lo=grid::cellAt(road->centre.x-32.,road->centre.z-32.);
    const auto hi=grid::cellAt(road->centre.x+32.,road->centre.z+32.);
    std::vector<glm::dvec3> slots;
    for (int z=lo.z;z<=hi.z;++z) for (int x=lo.x;x<=hi.x;++x) {
        const auto o=grid::cellOrigin({x,z});
        for (const auto& car:gen::parkCars(plan,{x,z},gen::planCell(plan,{x,z}))) {
            const glm::dvec3 p(o.x+car.pos.x,car.pos.y,o.y+car.pos.z);
            if (glm::distance(p,road->centre)<32.) slots.push_back(p);
        }
    }
    renderer.setHiddenCars(slots);
    const auto& people=game.people;
    std::vector<play_state::SittingPose> seated;
    const auto rotation=glm::rotate(glm::mat4(1),float(std::atan2(road->direction.x,road->direction.y)),glm::vec3(0,1,0));
    const auto at=[&](glm::vec3 p) { return road->centre+glm::dvec3(glm::mat3(rotation)*p); };
    const auto view=[&](glm::vec3 eye,glm::vec3 aim,float fov) {
        Camera camera;
        camera.place(at(eye));
        camera.lookAt(at(aim));
        camera.fovY=glm::radians(fov);
        return camera;
    };
    int w,h;
    SDL_GetWindowSizeInPixels(window,&w,&h);
    const auto capture=[&](const Camera& camera,const std::string& id) {
        renderer.setTreeViewer(camera.precisePosition());
        for (int i=0;i<3;++i) {
            beginUiFrame();
            ImGui::Render();
            renderer.draw(camera,w,h,false,now,0.);
            if (i==2) requestFrameCapture();
            presentWindow(window);
            renderer.collectGpuTimes();
        }
        const auto pixels=readFramePixels(w,h);
        return !pixels.empty() && writeRgbPng(path.substr(0,path.rfind('.'))+"-"+id+".png",w,h,pixels.data());
    };
    constexpr glm::vec3 centre(112,12,112);
    phys::World world;
    gen::CellColliders floor;
    floor.cell={0,0};
    floor.triangles={{0,12,0},{0,12,256},{256,12,0},{256,12,0},{0,12,256},{256,12,256}};
    world.addStatic(floor);
    for (bool open:{true,false}) {
        constexpr M formula[]{M::FormulaRed,M::FormulaBlue,M::FormulaGreen};
        constexpr glm::vec3 paint[]{{.94f,.038f,.009f},{1.f,.63f,.021f},{.021f,.23f,.69f}};
        std::vector<std::unique_ptr<phys::Vehicle>> cars;
        for (int i=0;i<3;++i) {
            const auto start=centre+glm::vec3(i==0 ? .4f : i==1 ? -2.63f : 3.34f,.15f,(open ? -40.f : -20.f)-i*2.7f);
            const auto spec=gen::carSpec(open ? formula[i] : M::Saetta);
            cars.push_back(std::make_unique<phys::Vehicle>(world,spec,start,0.f));
        }
        constexpr float dt=phys::World::kStep;
        for (int frame=-60;frame<172;++frame) {
            for (auto& car:cars) car->drive({.throttle=frame<0 ? 0.f : 1.f},dt);
            world.step();
            for (auto& car:cars) car->afterStep();
        }
        std::vector<VehicleDraw> vehicles;
        std::vector<glm::dvec3> feet;
        std::vector<glm::mat4> joints;
        std::vector<int> variants;
        for (int i=0;i<3;++i) {
            const auto& car=*cars[i];
            auto& d=vehicles.emplace_back();
            d.model=car.spec().model;
            d.paint=open ? gen::formula::paint(d.model) : paint[i];
            d.origin=at(glm::vec3(car.precisePosition())-centre);
            d.joints[0]=rotation*car.body(1.f,car.precisePosition());
            car.wheelJoints(car.body(1.f,car.precisePosition()),&d.joints[1]);
            for (int j=1;j<=4;++j) d.joints[j]=rotation*d.joints[j];
            d.sway=car.renderSway();
            d.speedKph=glm::length(car.velocity())*3.6f;
            const int id=People::rider(i);
            variants.push_back(id);
            driver::draw(people,id,driver::sitting(people,id,seated),d.model,car.steering(),
                         SeatFrame(d.origin,sprungBody(d.joints[0],d.sway)),feet.emplace_back(),joints);
        }
        const auto origin=glm::vec3(cars.front()->precisePosition())-centre;
        const auto shot=[&](const char* id,glm::vec3 offset,glm::vec3 aim,float fov) {
            const auto camera=view(origin+offset,origin+aim,fov);
            renderer.setVehicles(vehicles,{},{},{},{},{},camera.precisePosition());
            renderer.setCharacters(variants,feet,joints,camera.precisePosition());
            const std::string prefix=open ? "formula-" : "saetta-";
            return capture(camera,prefix+id);
        };
        std::printf("Leader %.2f km/h at z %.2f\n",vehicles.front().speedKph,origin.z);
        if (!shot("chase",{-1.85f,1.42f,-6.8f},{.3f,.93f,-.5f},47.f) ||
            !shot("pack",{-1.64f,1.04f,7.85f},{-.2f,.75f,-.92f},30.f) ||
            !shot("low",{3.51f,.64f,5.63f},{-.21f,.66f,-.2f},34.f) ||
            !shot("pass",{-4.43f,1.02f,4.35f},{-.52f,.67f,-1.23f},36.f) ||
            !shot("sprint",{5.14f,1.74f,5.72f},{-.4f,.62f,-.88f},31.f) ||
            !shot("front",{.4f,1.18f,9.43f},{0,.8f,-.77f},25.f) ||
            !shot("start",{1.f,4.52f,10.06f},{-.24f,.5f,-1.7f},26.f) ||
            !shot("grid",{1.96f,7.9f,-14.5f},{0,.64f,-2.f},27.f) ||
            !shot("overhead",{-.44f,14.f,1.f},{-.44f,.56f,-2.f},48.f) ||
            !shot("wall",{5.18f,1.14f,.38f},{0,.61f,-.69f},42.f) ||
            !shot("mirror",{.87f,1.15f,-10.97f},{-.05f,.83f,-1.f},35.f)) return false;
    }
    renderer.setCharacters({},{},{},road->centre);
    constexpr M models[]{M::Hatchback,M::CoupeShort,M::Estate,M::Executive,M::Suv,M::Saetta,M::Pickup,M::Van,M::Sedan,
                         M::CafeBike,M::SuperBike,M::CruiserBike};
    constexpr glm::vec3 paints[]{{.09f,.47f,.575f},{.88f,.16f,.046f},{.65f,.35f,.078f},
                                 {.44f,.45f,.48f},{.05f,.28f,.22f},{.9f,.029f,.014f}};
    int index=0;
    for (auto model:models) {
        const auto spec=gen::carSpec(model);
        const bool bike=gen::isBike(model);
        phys::Vehicle car(world,spec,centre+glm::vec3(0,.15f,0),0.f);
        for (int i=0;i<60;++i) {
            car.drive({},phys::World::kStep);
            world.step();
            car.afterStep();
        }
        VehicleDraw d;
        d.origin=at(glm::vec3(car.precisePosition())-centre);
        d.model=model;
        d.paint=paints[index%6];
        d.rider=bike;
        const auto body=car.body(1.f,car.precisePosition());
        car.wheelJoints(body,&d.joints[1]);
        d.joints[0]=body;
        for (auto& joint:d.joints) joint=rotation*joint;
        const float h=bike ? .91f : gen::carHalfExtents(model).y;
        const float l=spec.length;
        const auto shot=[&](const char* id,glm::vec3 offset,float fov) {
            const auto camera=view(offset+glm::vec3(0,h,0),{0,h,0},fov);
            renderer.setVehicles({d},{},{},{},{},{},camera.precisePosition());
            return capture(camera,id+std::to_string(index));
        };
        if (!shot("profile",{1.15f*l,.13f*l,.58f*l},bike ? 45.f : 34.f)) return false;
        if (bike) {
            d.riderShift={0,1};
            if (!shot("tuck",{-2.8f,.3f,.6f},42.f)) return false;
            d.riderShift={};
            d.cockpit=true;
            const auto eye=gen::carEye(model);
            const auto camera=view(eye,eye+glm::vec3(0,-.41f,1.f),82.f);
            renderer.setVehicles({d},{},{},{},{},{},camera.precisePosition());
            if (!capture(camera,"bars"+std::to_string(index))) return false;
        }
        ++index;
    }
    for (bool burnout:{false,true}) {
        if (burnout) {
            auto light=dayclock::at(dayclock::kDay+27.);
            light.weather={0,.72f,.28f,0};
            light.skyglow=1.f;
            renderer.setDaylight(light);
        }
        if (!skidSeries(centre,burnout,[&](VehicleDraw d,auto particles,const char* name,glm::vec3 eye,glm::vec3 focus,float fov) {
            const auto p=glm::vec3(d.origin)-centre;
            const auto camera=view(p+eye,p+focus,fov);
            d.origin=at(p);
            for (auto& joint:d.joints) joint=rotation*joint;
            for (auto& particle:particles) {
                particle.pos=at(glm::vec3(particle.pos)-centre);
                particle.vel=glm::mat3(rotation)*particle.vel;
            }
            renderer.setVehicles({d},{},{},{},{},{},camera.precisePosition());
            if (d.rider) {
                renderer.setCharacters({},{},{},camera.precisePosition());
            } else {
                const int id=People::rider(0);
                glm::dvec3 feet;
                std::vector<glm::mat4> joints;
                driver::draw(people,id,driver::sitting(people,id,seated),d.model,d.steer,
                             SeatFrame(d.origin,sprungBody(d.joints[0],d.sway)),feet,joints);
                renderer.setCharacters({id},{feet},joints,camera.precisePosition());
            }
            renderer.setParticles(particles,now);
            return capture(camera,name);
        })) return false;
    }
    return true;
}
}
