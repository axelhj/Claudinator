#pragma once
#include "gen/car_study.hpp"
#include "wheelie_stage.hpp"
#include "car_camera.hpp"
#include "gen/motorcycle_pose.hpp"
#include "study_capture.hpp"
#include "character_stage.hpp"
#include "gen/interior.hpp"
#include "gen/forecourt.hpp"
#include "gen/public_space.hpp"
namespace vehicle_lab {
constexpr glm::vec3 centre(112,12,112);
inline Camera view(glm::vec3 eye, glm::vec3 target, float fov) {
    Camera camera;
    camera.place(centre+eye);
    camera.lookAt(centre+target);
    camera.fovY = glm::radians(fov);
    return camera;
}
inline void platform(StudyCapture& lab, std::vector<Vertex> model = {}, bool river=false, bool site=false) {
    MeshBuilder m(model);
    m.surface = {river ? Material::LakeWater : Material::Concrete,{.58f,.61f,.63f}};
    m.box({0,site?-.27f:-.085f,0},{105,.085f,105},kTop);
    if (river) {
        for (auto& v : model) {
            v.uv = {2.f,1.f};
            v.normal = {.125f,1.f,0.f};
            v.color = glm::vec3(1);
        }
    } else if(!site) {
        m.surface={Material::TrimPaint,{.21f,.225f,.235f}};
        for (int k=-9;k<=9;++k) {
            m.box({k*4.f+2.f,.001f,0},{.006f,.001f,45},kTop);
            m.box({0,.001f,k*4.f+2.f},{45,.001f,.008f},kTop);
        }
    }
    for (float side : {-1.f,1.f}) {
        m.surface={Material::Concrete,{.83f,.81f,.74f}};
        if(!site) m.box({0,.16f,side*27.f},{45,.28f,.48f});
        if(!site) m.box({side*27.f,.16f,0},{.48f,.28f,27.f});
        for (int i=0;i<18;++i) {
            m.surface={Material::TrimPaint,{.48f,.53f,.59f}};
            const float h = 2.f+2.7f*std::sin(float(i*13))+.33f*(i%7);
            m.box({i*11.f-94.f,h-3.f,side*91.f},{4.f,h+3.f,6.f});
            m.box({side*87.f,h-2.f,i*10.f-84.f},{5.f,h+2.f,3.f});
        }
    }
    for (auto& vertex : model) vertex.pos += centre;
    lab.renderer.uploadCell({0,0},0,pack::indexedCell(model),{},false,false);
    lab.renderer.stream(256u<<20,lab.now+=1.,{centre.x,centre.z});
    lab.now += 1.;
}
inline bool cabins(StudyCapture& lab, bool extra=false) {
    platform(lab);
    for (int i=0;i<(extra?int(gen::Craft::Count):4);++i) {
        AircraftDraw craft;
        craft.craft = gen::Craft(i);
        craft.origin = centre + glm::vec3(0,8,0);
        craft.joints.fill(glm::mat4(1));
        craft.cockpit = true;
        lab.renderer.setVehicles({},{craft});
        const auto eye = gen::craftSpec(craft.craft).eye+glm::vec3(0,8,0);
        if (!lab.capture(view(eye,eye+glm::vec3(0,-.14f,1),66),"flight-"+std::to_string(i),lab.now)) return false;
        if (extra) {
            const auto back=view(eye,eye+glm::vec3(0,0,-1),76);
            if (!lab.capture(back,"aft-"+std::to_string(i),lab.now)) return false;
            if (craft.craft==gen::Craft::Widebody) {
                if (!lab.capture(view(eye,eye+glm::vec3(-.5f,.17f,-.866f),76),"flight-deck",lab.now)) return false;
                if (!lab.capture(view(eye,eye+glm::vec3(0,.94f,.34f),77),"overhead",lab.now)) return false;
            }
            if (craft.craft==gen::Craft::Widebody || craft.craft==gen::Craft::Cessna || craft.craft==gen::Craft::Jet) {
                craft.cockpit=false;
                craft.origin=centre;
                lab.renderer.setVehicles({},{craft});
                if (craft.craft==gen::Craft::Widebody) {
                    if (!lab.capture(view({8.1f,7.56f,38.2f},{0,6.12f,28.5f},36),"wide-nose",lab.now) ||
                        !lab.capture(view({0,6.8f,40.f},{0,6.31f,28.3f},34),"wide-front",lab.now)) return false;
                } else if (craft.craft==gen::Craft::Jet) {
                    if (!lab.capture(view({3.15f,2.71f,9.4f},{0,2.01f,4.95f},34),"jet-nose",lab.now) ||
                        !lab.capture(view({6.8f,2.72f,7.4f},{0,1.81f,2.36f},43),"jet-profile",lab.now)) return false;
                } else {
                    if (!lab.capture(view({6.8f,1.52f,1.68f},{0,1.46f,1.13f},27),"prop-profile",lab.now) ||
                        !lab.capture(view({3.7f,1.84f,6.5f},{0,1.33f,1.73f},31),"prop-nose",lab.now)) return false;
                }
            }
        }
    }
    constexpr gen::Model cabins[]{gen::Model::Sedan,gen::Model::Executive,gen::Model::Suv,
                                  gen::Model::Hatchback,gen::Model::Coupe,gen::Model::Saetta,
                                  gen::Model::HatchUpright,gen::Model::CoupeShort};
    for (int i=0; i<(extra?8:3); ++i) {
        VehicleDraw car;
        car.model = cabins[i];
        car.origin=centre;
        car.paint={.12f,.29f,.42f};
        car.joints.fill(glm::mat4(1));
        const auto spec=gen::carSpec(car.model);
        for (int k=1;k<=4;++k)
            car.joints[k][3]={(k%2?1.f:-1.f)*spec.track,spec.wheelR,(k<=2?.5f:-.5f)*spec.wheelbase,1};
        car.cockpit=true;
        const auto eye=gen::carEye(car.model);
        lab.renderer.setVehicles({car},{},{},{},{},{},centre+eye);
        if (!lab.capture(view(eye,eye+glm::vec3(0,-.12f,1),72),"glass-"+std::to_string(i),lab.now)) return false;
        if (extra) {
            if (!lab.capture(view(eye,eye+glm::vec3(0,.35f,1),78),"header-"+std::to_string(i),lab.now)) return false;
            if (!lab.capture(view(eye,eye-glm::vec3(0,0,1),77),"rear-"+std::to_string(i),lab.now)) return false;
            if (!lab.capture(view(eye,eye+glm::vec3(.73f,-.41f,1),75),"dash-"+std::to_string(i),lab.now)) return false;
        }
    }
    platform(lab,{},true);
    for (int i=0;i<3;++i) {
        BoatDraw draw;
        draw.origin=centre;
        draw.rotation=glm::mat4(1);
        draw.kind=gen::BoatKind(int(gen::BoatKind::Fishing)+i);
        draw.crew=true;
        draw.seed=i+2;
        lab.renderer.setVehicles({},{},{},{draw});
        const float l = gen::boatSize(draw.kind).length;
        if (!lab.capture(view({.89f*l,.57f*l,.69f*l},{0,.19f*l,0},39),"river-"+std::to_string(i),lab.now)) return false;
        if (extra) {
            const auto seat=gen::helm(draw.kind);
            const float dir=i==2?-1.f:1.f;
            if (!lab.capture(view(seat+glm::vec3(i==2?-.99f:.61f,.84f,dir*1.71f),seat+glm::vec3(0,.47f,0),42),
                             "crew-"+std::to_string(i),lab.now)) return false;
        }
    }
    lab.renderer.setVehicles({});
    return true;
}

inline bool streetscape(StudyCapture& lab) {
    using Type=gen::BuildingType;
    const auto sample=[&](Type type,int seed,std::string name) {
        const float span=type==Type::HighRise?17.f:12.f;
        const gen::Footprint lot{{-span,-span},{span,span}};
        auto params=gen::randomBuilding(type,seed,lot,0);
        std::vector<Vertex> mesh;
        MeshBuilder m(mesh);
        gen::generateBuilding(m,params,0);
        platform(lab,std::move(mesh));
        const auto bounds=gen::footprintOf(params);
        const auto mid=bounds.centre();
        if (type==Type::HighRise) {
            gen::Placement b;
            b.type=type; b.seed=seed; b.lot=lot; b.footprint=bounds;
            b.centre={centre.x,centre.z}; b.base=centre.y;
            const auto plan=gen::interiorPlan(b,{0,0});
            if (!plan) return false;
            const auto z=bounds.max.y;
            const auto c=view({6,1.63f,z+8.f},{0,2.52f,z-2.f},52);
            if (!lab.capture(c,"tower-closed",lab.now)) return false;
            lab.renderer.setInterior(&*plan,-1,.5f);
            if (!lab.capture(c,"tower-mid",lab.now)) return false;
            lab.renderer.setInterior(&*plan,-1,1.f);
            if (!lab.capture(c,"tower-open",lab.now)) return false;
            lab.renderer.setInterior(nullptr,0);
            return true;
        }
        const float h=type==Type::Barn?4.6f:3.58f;
        const auto target=glm::vec3(mid.x,h,mid.y);
        return lab.capture(view(target+glm::vec3(15,4,23),target,38),name,lab.now);
    };
    for (int i=0;i<5;++i) {
        int seed=1;
        while (rng::hash(std::uint64_t(seed),0xFAE0)%5!=unsigned(i)) ++seed;
        if (!sample(Type::Barn,seed,"barn-"+std::to_string(i))) return false;
    }
    for (int i=0;i<5;++i)
        if (!sample(i%2?Type::Victorian:Type::Villa,41+i,"home-"+std::to_string(i))) return false;
    {
        town::Plot walk;
        walk.centre={0,0}; walk.size={108,36}; walk.site=town::PublicSite::Paseo; walk.seed=42;
        terrain::Island flat(42);
        flat.setGroundProfile([](std::uint64_t,glm::dvec2) { return 0.; });
        std::vector<Vertex> street;
        MeshBuilder m(street);
        gen::addPublicSpace(m,flat,walk,{},0);
        platform(lab,std::move(street),false,true);
        if(!lab.capture(view({-45,2,1},{-5,2.5f,-3},74),"promenade",lab.now)) return false;
        if(!lab.capture(view({-7,1.7f,-3},{2,2.4f,-12},76),"fountain",lab.now)) return false;
    }
    gen::Placement stop;
    stop.fuel=stop.services=true; stop.footing=-.6f;
    std::vector<Vertex> v;
    MeshBuilder m(v);
    gen::drawForecourt(m,stop,0);
    for(float x:{-16.f,-12.8f,-2.f,7.f,15.f,22.f}) {
        auto car=gen::plantMesh(gen::Model::Sedan,0);
        for(auto& q:car) { q.pos+=glm::vec3(x,0,x<0?8.f:-5.f); v.push_back(q); }
    }
    platform(lab,std::move(v),false,true);
    if(!lab.capture(view({-34.8f,1.65f,10.4f},{-34.8f,1.76f,5.f},44),"fuel-shop",lab.now) ||
       !lab.capture(view({-34.8f,1.68f,3.35f},{-34.8f,1.64f,-.92f},42),"fuel-counter",lab.now)) return false;
    if(!lab.capture(view({12,29,76},{0,1,1},43),"road-stop",lab.now)) return false;
    if(!lab.capture(view({22,1.8f,2},{24,2.4f,-13},65),"diner",lab.now)) return false;
    return sample(Type::HighRise,47,"tower");
}

// --garage-stage DIR --view riders. Use the same articulated actor and paint
// path as gameplay, including a rider beyond the normal car interior range.
inline bool riders(SDL_Window* window, const std::string& path, const char* shaders, std::uint64_t seed) {
    StudyCapture lab;
    if (!lab.init(window,path,shaders)) return false;
    using M=gen::Model;
    using B=gen::BuildingType;
    std::vector<Vertex> street;
    MeshBuilder m(street);
    m.surface={Material::Asphalt};
    m.box({0,-.08f,0},{5.45f,.08f,90},kTop);
    for (float side : {-1.f,1.f}) {
        m.surface={Material::Paving};
        m.box({side*14.f,0,0},{8.5f,.14f,90},kNoBottom);
        m.surface={Material::Kerb};
        m.box({side*5.45f,0,0},{.09f,.154f,90},kNoBottom);
        m.surface={Material::TrimPaint,{.84f,.84f,.78f}};
        m.box({side*5.04f,0,0},{.061f,.005f,90},kTop);
        for (int i=-11;i<11;++i) {
            if (side<0) m.surface={Material::TrimPaint,{.85f,.57f,.093f}};
            m.box({side*1.68f,0,i*8.f},{.069f,.006f,side<0 ? 4.f : 1.75f},kTop);
        }
        for (int i=-3;i<=2;++i) {
            const float x=side*20.f,z=i*25.f;
            const auto type=i==-2 ? B::HighRise : (i%2 ? B::Loft : B::Office);
            const gen::Footprint lot{{x-10.8f,z-12.1f},{x+10.8f,z+12.1f}};
            MeshBuilder facade(street);
            gen::generateBuilding(facade,gen::randomBuilding(type,seed++,lot,side<0?1:3,true,true),
                                  i>=-1 && i<=1 ? 0 : 1);
            for (float dz : {-7.f,5.f}) {
                auto palm=gen::plantMesh(i%2 ? M::PalmA : M::PalmB,0);
                for (auto v : palm) {
                    v.pos=v.pos*.71f+glm::vec3(side*6.67f,.14f,z+dz);
                    street.push_back(v);
                }
            }
        }
    }
    platform(lab,std::move(street),false,true);
    std::vector<VehicleDraw> flow;
    const auto actor=[&](M model, float x, float z, glm::vec3 color, float bank=0.f) {
        auto& d=flow.emplace_back();
        d.model=model;
        d.origin=centre+glm::vec3(x,0,z);
        d.paint=color;
        d.rider=gen::isBike(model);
        d.sway.y=bank;
        const auto spec=gen::carSpec(model);
        d.joints[0]=glm::rotate(glm::mat4(1),x<0 ? 3.14159265f : 0.f,glm::vec3(0,1,0));
        for (int k=1;k<=4;++k) {
            const float track=d.rider ? 0.f : (k%2?1.f:-1.f)*spec.track;
            d.joints[k]=glm::translate(sprungBody(d.joints[0],d.sway),{track,spec.wheelR,(k<=2?.5f:-.5f)*spec.wheelbase});
            if (!(k%2)) d.joints[k]=glm::rotate(d.joints[k],3.14159265f,glm::vec3(0,1,0));
        }
    };
    actor(M::CafeBike,0,0,{.064f,.32f,.24f},-.087f);
    actor(M::CruiserBike,3.3f,-1.3f,{.6f,.078f,.032f});
    actor(M::Saetta,0,-8,{.87f,.035f,.023f});
    actor(M::HatchUpright,3.3f,-12,{.71f,.73f,.78f});
    actor(M::Estate,-3.3f,-6,{.21f,.27f,.32f});
    actor(M::Van,-3.3f,-19,{.85f,.85f,.86f});
    actor(M::Sedan,0,-19,{.071f,.087f,.142f});
    actor(M::SuperBike,3.3f,-5.f,{.905f,.087f,.025f});
    const auto shot=[&](glm::vec3 p, glm::vec3 target, float fov, const char* name) {
        lab.renderer.setVehicles(flow,{},{},{},{},{},centre+p);
        return lab.capture(view(p,target,fov),name,lab.now);
    };
    if (!shot({-1.1f,1.3f,5.1f},{1.34f,.93f,-.79f},34,"riders") ||
        !shot({-2.9f,1.33f,1.32f},{0,.91f,0},42,"cafe") ||
        !shot({5.32f,1.23f,1.32f},{3.3f,.89f,-1.3f},40,"cruiser") ||
        !shot({0,3.8f,gen::kPlantNear+5.f},{1.6f,.91f,0},1.7f,"rider-range")) return false;
    if (!shot({5.76f,1.12f,-3.8f},{3.3f,.85f,-5.f},43,"superbike")) return false;
    const auto cockpit=[&](VehicleDraw& bike,const char* name,float kph=115.f,bool lifted=false) {
        bike.cockpit=true;
        bike.speedKph=kph;
        CarCamera cam;
        cam.select(CarCamera::View::FirstPerson);
        cam.update(sprungBody(bike.joints[0],bike.sway),gen::carHalfExtents(bike.model),{},{},.016f,{},gen::carEye(bike.model),true,
                   gen::bike::viewShift(bike.model,bike.riderShift)+(lifted ? gen::bike::wheelieVisor(bike.joints[0]) : glm::vec3(0)));
        Camera view; view.place(bike.origin+glm::dvec3(cam.pos));
        view.yaw=cam.yaw; view.pitch=cam.pitch;
        view.fovY=CarCamera::kBikeFov;
        lab.renderer.setVehicles(flow,{},{},{},{},{},view.precisePosition());
        const bool ok=lab.capture(view,name,lab.now);
        bike.cockpit=false;
        return ok;
    };
    if (!cockpit(flow[1],"handlebars") || !cockpit(flow[0],"handlebars-cafe") ||
        !cockpit(flow.back(),"handlebars-superbike")) return false;
    auto& sport=flow.back();
    for (float side:{-1.f,1.f}) {
        sport.riderShift={side,0};
        if (!shot({3.3f,1.3f,-8.5f},{3.3f,1.05f,-5.f},35,side>0 ? "lean-left" : "lean-right") ||
            !cockpit(sport,side>0 ? "visor-left" : "visor-right")) return false;
        sport.riderShift={0,side};
        if (!shot({6.35f,1.21f,-5.f},{3.3f,.93f,-5.f},40,side>0 ? "lean-forward" : "lean-back") ||
            !cockpit(sport,side>0 ? "visor-forward" : "visor-back")) return false;
    }
    sport.riderShift={};
    if (!wheelieStudy(sport,cockpit)) return false;
    if (!characters(lab,seed,sport,centre,[](auto eye,auto target,float fov) { return view(eye,target,fov); })) return false;
    lab.renderer.setCharacters({},{},{},{});
    // Hold the camera fixed across both locks. Only the front wheel
    // joint is steered, just as in gameplay. Include the cheaper mesh.
    const auto turn=[&](VehicleDraw& bike,float angle) {
        const auto spec=gen::carSpec(bike.model);
        const auto frame=sprungBody(bike.joints[0],bike.sway);
        const auto hub=glm::translate(frame,{0,spec.wheelR,.5f*spec.wheelbase});
        bike.joints[1]=glm::rotate(hub,angle,glm::vec3(0,1,0));
    };
    for (float angle : {-.48f,.48f}) {
        const bool right=angle<0;
        turn(flow[0],angle);
        turn(flow[1],angle);
        turn(flow.back(),angle);
        if (!cockpit(flow.back(),right ? "lock-right" : "lock-left",12.f) ||
            !cockpit(flow[1],right ? "cruiser-right" : "cruiser-left",12.f) ||
            !shot({5.76f,1.12f,-3.8f},{3.3f,.85f,-5.f},43,right ? "fork-right" : "fork-left") ||
            !shot({1.87f,1.43f,2.4f},{0,.91f,0},39,right ? "cafe-right" : "cafe-left")) return false;
    }
    if (!shot({1.2f,1.55f,9.f},{1.6f,.87f,-.5f},17,"fork-range")) return false;
    flow.back().sway.y=.68f;
    turn(flow.back(),-.012f);
    return cockpit(flow.back(),"handlebars-banked");
}

inline bool garage(SDL_Window* window, const std::string& path, const char* shaders, std::uint64_t) {
    StudyCapture lab;
    if (!lab.init(window,path,shaders) || !streetscape(lab) || !cabins(lab,true)) return false;
    using M=gen::Model;
    platform(lab);
    std::vector<VehicleDraw> rig;
    for (auto model : {M::Semi,M::FreightTrailer,M::Van,M::BoxVan}) {
        VehicleDraw d;
        d.model=model;
        d.origin=centre;
        d.paint={.12f,.29f,.42f};
        d.joints.fill(glm::mat4(1));
        const auto spec=gen::carSpec(model);
        const bool rear=model==M::FreightTrailer;
        if (rear) d.origin.z-=7.2;
        for (int k=1;k<=4;++k)
            d.joints[k][3]={(k%2?1.f:-1.f)*spec.track,spec.wheelR,(k<=2?.5f:-.5f)*spec.wheelbase-(rear?4.25f:0.f),1};
        for (int k : {2,4}) d.joints[k]=glm::rotate(d.joints[k],3.14159265f,glm::vec3(0,1,0));
        if (model==M::Semi) { rig.push_back(d); continue; }
        rig.push_back(d);
        lab.renderer.setVehicles(rig,{},{},{},{},{},centre);
        const auto p=rear?glm::vec3(13.6f,4.6f,8.3f):glm::vec3(5.1f,2.1f,5.4f);
        const auto t=rear?glm::vec3(0,1.88f,-4.85f):glm::vec3(0,1.18f,0);
        const std::string name=rear?"truck":model==M::Van?"van":"box";
        if (!lab.capture(view(p,t,33),name,lab.now)) return false;
        if (rear && !lab.capture(view({-18,5,-21},{0,1.87f,-6.7f},33),"truck-back",lab.now)) return false;
        rig.clear();
    }
    lab.renderer.setVehicles({});
    constexpr M cars[]{M::Hatchback,M::Coupe,M::Saetta,M::Executive,M::Suv,M::Estate};
    constexpr glm::vec3 paints[]{{.09f,.37f,.425f},{.70f,.11f,.046f},{.86f,.025f,.012f},
                                 {.44f,.44f,.48f},{.2f,.29f,.245f},{.53f,.305f,.11f}};
    for (int group=0;group<=7;++group) {
        const bool bike=group>=6;
        const float length=bike ? 2.26f : gen::carSpec(cars[group]).length;
        for (int option=0;option<(group<2?3:group==6?2:1);++option) {
            auto mesh=bike ? gen::study::motorcycle(group==7?1:4+option) :
                      group<2 ? gen::car_detail::preview(cars[group],option) : gen::carMesh(cars[group],0);
            if (!bike) for (auto& v : mesh) if (v.material==std::uint32_t(Material::CarPaint)) v.color*=paints[group];
            platform(lab,std::move(mesh));
            const glm::vec3 target(0,bike?.61f:.754f,0);
            const auto stem=std::to_string(group)+"-"+std::to_string(option)+"-";
            int angle=0;
            for (auto offset : {glm::vec3(.864f,.263f,.825f),glm::vec3(1.229f,.099f,0),glm::vec3(-.84f,.236f,-.864f)}) {
                const auto c=view(target+length*offset,target,bike?36:35);
                if (!lab.capture(c,stem+std::to_string(angle++),lab.now)) return false;
            }
        }
    }
    return true;
}

inline bool run(SDL_Window* window, const std::string& path, const char* shaders, std::uint64_t) {
    StudyCapture lab;
    if (!lab.init(window,path,shaders) || !cabins(lab)) return false;
    for (int group=0;group<7;++group) {
        const bool bike=group>=5;
        const float length=bike ? 2.26f : gen::carSpec(gen::study::bases[group]).length;
        for (int option=0;option<(bike?2:3);++option) {
            platform(lab,bike ? gen::study::motorcycle((group-5)*2+option) : gen::study::coach(group,option));
            const glm::vec3 target(0,bike?.61f:.785f,0);
            const auto stem=std::to_string(group)+"-"+std::to_string(option)+"-";
            int angle=0;
            for (auto offset : {glm::vec3(.864f,.263f,.825f),glm::vec3(1.229f,.099f,0),glm::vec3(-.84f,.236f,-.864f)}) {
                const auto c=view(target+length*offset,target,bike?36:35);
                if (!lab.capture(c,stem+std::to_string(angle++),lab.now)) return false;
            }
        }
    }
    return true;
}
}
