#include "renderer_backend.hpp"

#include "app_window.hpp"
#include "gen/aircraft.hpp"
#include "gen/boat.hpp"
#include "gen/car.hpp"
#include "gen/cinders.hpp"
#include "police/livery.hpp"
#include "gen/motorcycle.hpp"
#include "gen/fence.hpp"
#include "gen/formula.hpp"
#include "gen/wheel_loader.hpp"
#include "gen/train.hpp"
#include "gen/weapon.hpp"
#include "armoury_stock.hpp"
#include "mesh.hpp"

namespace {

std::unique_ptr<vk::PackedMesh> upload(const std::vector<Vertex>& vertices) {
    return vk::PackedMesh::create(appGraphicsContext(), pack::indexedCell(vertices));
}

glm::mat4 cleanJoint(glm::mat4 joint) {
    joint[0][3] = joint[1][3] = joint[2][3] = 0.0f;
    joint[3][3] = 1.0f;
    return joint;
}

}

void Renderer::setVehicles(const std::vector<VehicleDraw>& vehicles, const std::vector<AircraftDraw>& aircraft,
                           const std::vector<TrainDraw>& trains, const std::vector<BoatDraw>& boats,
                           const std::vector<weapons::Draw>& items, const std::vector<weapons::Table>& tables, glm::dvec3 eye) {
    auto& b = *backend_;
    b.actors.clear();
    b.vehicleCasters.current.clear();
    b.headlights.clear();
    b.beacons.clear();
    const auto add = [&](const auto& mesh, glm::dvec3 origin, const glm::mat4& matrix,
                         glm::vec3 tint = glm::vec3(1.0f), bool carPaintOnly = false, bool cabinGlass = false) {
        if (mesh && mesh->count()) b.actors.push_back({mesh.get(), origin, cleanJoint(matrix), tint, carPaintOnly, cabinGlass});
    };
    for (const auto& car : vehicles) {
        const bool bike = gen::isBike(car.model);
        const double distance = glm::distance(car.origin, eye);
        const bool cabin = !bike && !car.burnt && distance < gen::kPlantNear;
        const bool closeBike = bike && !car.burnt && (car.cockpit || distance < gen::kBikeDetailRange);
        auto [it, created] = b.carModels.try_emplace({car.model, cabin || closeBike, car.burnt, car.cockpit, car.patrol});
        auto& meshes = it->second;
        if (created) {
            auto uploadPart = [&](std::vector<Vertex> vertices) {
                if (car.burnt) gen::cinders::wreck(vertices);
                return upload(vertices);
            };
            if (car.patrol && !car.burnt)
                for (int i=0;i<2;++i) meshes.flash[i]=uploadPart(police::livery::flash(car.model,i));
            meshes.wheel = uploadPart(closeBike ? gen::bike::wheel(car.model,false,true) : gen::carWheel(car.model));
            if (bike) {
                gen::study::BikeFront front;
                gen::CarParts parts;
                parts.body=gen::bike::mesh(car.model,false,closeBike,&front);
                if (car.patrol) police::livery::equip(parts,car.model);
                meshes.body=uploadPart(std::move(parts.body));
                meshes.steering=uploadPart(std::move(front.bars));
                meshes.fork=uploadPart(std::move(front.fork));
                meshes.axle=uploadPart(std::move(front.axle));
                meshes.rear=uploadPart(gen::bike::wheel(car.model,true,closeBike));
                if (closeBike) meshes.needle=uploadPart(gen::bike::detail::needle());
                if (!car.burnt) {
                    gen::bike::RiderArms arms;
                    meshes.rider=uploadPart(gen::bike::rider(car.model,car.cockpit,&arms));
                    if (!car.cockpit) meshes.torso=uploadPart(std::move(arms.torso));
                    meshes.hands=uploadPart(std::move(arms.hands));
                    for (int i=0;i<2;++i) {
                        meshes.upper[i]=uploadPart(std::move(arms.upper[i]));
                        meshes.lower[i]=uploadPart(std::move(arms.lower[i]));
                    }
                }
            } else {
                auto parts = gen::carParts(car.model,cabin,car.cockpit);
                if (car.model==gen::Model::WheelLoader)
                    for (auto& link:gen::loader::linkage(cabin)) meshes.loader.push_back(uploadPart(std::move(link)));
                if (car.patrol) police::livery::equip(parts,car.model);
                meshes.body = uploadPart(std::move(parts.body));
                for (int side = 0; side < 2; ++side) meshes.doors[side] = uploadPart(std::move(parts.doors[side]));
                meshes.steering = uploadPart(std::move(parts.steering));
                if (gen::isFormula(car.model) && cabin) meshes.needle = uploadPart(gen::formula::bar());
            }
        }
        const auto body = sprungBody(car.joints[0], car.sway);
        const auto front = bike ? gen::bike::frontPose(car.model,body,car.joints[1]) : gen::bike::FrontPose{};
        const bool freight=car.model==gen::Model::FreightTrailer;
        if (!freight && !gen::isFormula(car.model) && !car.burnt && distance < 125.0) {
            const auto half = gen::carHalfExtents(car.model);
            const auto lamp = bike && car.model!=gen::Model::SuperBike ? body*front.bars : body;
            const auto lens=car.model==gen::Model::WheelLoader ? gen::loader::workLamp :
                bike ? glm::vec3(0,.94f,.65f) : glm::vec3(half.x*.72f,half.y*.83f,half.z-.05f);
            const glm::dvec3 lamps(lamp*glm::vec4(0,lens.y,lens.z,1));
            b.headlights.push_back({car.origin+lamps,glm::vec3(lamp[2]),lens.x,distance});
        }
        const auto paint = car.burnt ? gen::cinders::paint(car.paint,car.burnAge) : car.paint;
        const auto first = b.actors.size();
        add(meshes.body, car.origin, body, paint, true, car.cockpit);
        if (car.patrol && car.flash>=0 && !car.burnt) {
            add(meshes.flash[car.flash%2],car.origin,body,glm::vec3(3.2f));
            if (distance<70.) {
                const auto centre=police::livery::flashPosition(car.model,car.flash);
                const auto at=car.origin+glm::dvec3(body*glm::vec4(centre,1.f));
                b.beacons.emplace_back(at,car.flash ? -2. : -1.);
            }
        }
        if (bike) {
            const auto bars=body*front.bars;
            add(meshes.steering,car.origin,bars,paint,true);
            add(meshes.fork,car.origin,body*front.fork,paint,true);
            add(meshes.axle,car.origin,body*front.axle,paint,true);
            add(meshes.wheel,car.origin,wheelTransform(front.wheel));
            add(meshes.rear,car.origin,wheelTransform(car.joints[3]));
            if (car.rider && !car.burnt) {
                const auto torso=gen::bike::torsoPose(car.model,car.riderShift);
                add(meshes.rider,car.origin,body);
                if (!car.cockpit) add(meshes.torso,car.origin,body*torso);
                add(meshes.hands,car.origin,bars);
                for (int i=0;i<2;++i) {
                    const auto arm=gen::bike::arm(car.model,car.cockpit,i ? 1.f : -1.f);
                    const auto pose=gen::bike::armPose(arm,front.bars,car.cockpit,torso);
                    add(meshes.upper[i],car.origin,body*pose.upper);
                    add(meshes.lower[i],car.origin,body*pose.lower);
                }
            }
            if (closeBike) {
                using namespace gen::bike::detail;
                add(meshes.needle,car.origin,glm::rotate(bars*dial(car.model),dialAngle(car.speedKph),ahead));
            }
        } else {
            if (car.model==gen::Model::WheelLoader) {
                const auto pose=gen::loader::pose(car.liftAngle);
                for (std::size_t i=0;i<pose.size();++i)
                    add(meshes.loader[i],car.origin,body*pose[i],paint,true);
            }
            if (!freight) {
                const auto rim = body * gen::carSteeringFrame(car.model, car.steer);
                add(meshes.steering, car.origin, rim);
                if (gen::isFormula(car.model) && cabin)
                    add(meshes.needle, car.origin, rim * gen::formula::barFrame(car.speedKph));
            }
            for (int i = 1; i < 5; ++i)
                add(meshes.wheel, car.origin, wheelTransform(car.joints[i]));
            if (!freight) for (int side = 0; side < 2; ++side)
                add(meshes.doors[side], car.origin, body * gen::carDoorFrame(car.model, side, car.doors[side]), paint, true, car.cockpit);
        }
        const float radius = glm::length(gen::carHalfExtents(car.model)) + 2.5f;
        b.vehicleCasters.car(car,body,radius);
        for (auto j = first; j < b.actors.size(); ++j) {
            b.actors[j].radius = radius;
            b.actors[j].burnAge = car.burnAge;
        }
    }
    std::stable_sort(b.headlights.begin(), b.headlights.end(), [](const auto& a, const auto& c) {
        return a.distance < c.distance;
    });
    if (b.headlights.size() > 4) b.headlights.resize(4);
    for (const auto& plane : aircraft) {
        auto [it, created] = b.aircraftModels.try_emplace(std::pair(plane.craft, plane.cockpit));
        auto& meshes = it->second;
        if (created) {
            meshes.push_back(upload(gen::craftBody(plane.craft, plane.cockpit)));
            meshes.push_back(upload(gen::craftProp(plane.craft)));
            meshes.push_back(upload(gen::craftGear(plane.craft)));
            if (!gen::helicopter(plane.craft)) {
                const auto spec = gen::craftSpec(plane.craft);
                for (int i = 0; i < gen::kCraftWheels; ++i)
                    meshes.push_back(upload(gen::craftTyre(gen::craftWheel(spec, i))));
            }
        }
        const auto first=b.actors.size();
        const float radius=b.vehicleCasters.aircraft(plane);
        for (std::size_t i = 0; i < meshes.size(); ++i)
            add(meshes[i], plane.origin, plane.joints[i], glm::vec3(plane.burnt ? 0.2f : 1.0f), false, i == 0 && plane.cockpit);
        if (plane.craft==gen::Craft::Bomber) {
            auto second=plane.joints[1];
            second[3]-=plane.joints[0][0]*(2.f*gen::kBomberEngine);
            add(meshes[1],plane.origin,second,glm::vec3(plane.burnt ? .2f : 1.f));
        }
        for (auto j=first;j<b.actors.size();++j) {
            b.actors[j].radius=radius;
            b.actors[j].aircraft=true;
        }
    }
    if (!trains.empty() && !b.trainModels[0]) {
        b.trainModels[0] = upload(gen::trainHead());
        b.trainModels[1] = upload(gen::trainCar(false));
        b.trainModels[2] = upload(gen::trainCar(true));
    }
    for (const auto& train : trains) {
        if (train.local) {
            for (int i=0;i<2;++i) {
                const bool cab=i==0 && train.cockpit;
                auto& mesh=b.trainModels[cab ? 5 : 4];
                if (!mesh) mesh=upload(gen::localCab(cab));
                add(mesh,train.origin,train.joints[i],glm::vec3(1),false,cab);
            }
            continue;
        }
        if (train.cockpit && !b.trainModels[3]) b.trainModels[3] = upload(gen::trainHead(true));
        for (int i = 0; i < gen::kTrainCars; ++i)
            if (!train.underground[i]) add(b.trainModels[i == 0 && train.cockpit ? 3 : i == 0 || i == gen::kTrainCars - 1 ? 0 :
                              (i == 2 || i == 5 ? 2 : 1)], train.origin, train.joints[i], glm::vec3(1), false, i == 0 && train.cockpit);
    }

    for (const auto& boat : boats) {
        auto [it, created] = b.boatModels.try_emplace({boat.kind, boat.seed, boat.cockpit, boat.crew});
        auto& model = it->second;
        if (created) {
            std::vector<Vertex> vertices, sail;
            MeshBuilder builder(vertices), mainsail(sail);
            gen::addBoat(builder, boat.kind, boat.seed, 1, boat.cockpit, boat.crew, &mainsail);
            model.hull = upload(vertices);
            if (!sail.empty()) model.mainsail = upload(sail);
        }
        add(model.hull, boat.origin, boat.rotation, glm::vec3(1), false, boat.cockpit);
        if (model.mainsail) add(model.mainsail, boat.origin, gen::sailPose(boat.rotation, boat.sailAngle));
    }
    b.counterLamp.reset();
    b.counterStock.clear();
    const auto here=grid::cellAt(eye.x,eye.z);
    if (const auto it=b.cells.find(grid::key(here)); it!=b.cells.end() && !it->second.counters.empty()) {
        const auto origin=grid::cellOrigin(here);
        if (const auto* room=weapons::shop::nearest(it->second.counters,origin,eye)) {
            weapons::shop::display(b.counterStock,*room,origin);
            b.counterLamp=Backend::CounterLamp{room->world(glm::vec3(0),origin),room->front,room->lip};
        }
    }
    const auto drawItem=[&](const weapons::Draw& item) {
        auto [it, created] = b.weaponModels.try_emplace(std::pair(item.id, item.visual));
        auto& model = it->second;
        if (created) {
            const auto parts = gen::weaponParts(item.id, item.visual);
            model.body = upload(parts.body);
            if (!parts.barrels.empty()) model.barrels = upload(parts.barrels);
        }
        add(model.body, item.at, item.pose);
        if (model.barrels) add(model.barrels, item.at, gen::barrelPose(item));
    };
    for (const auto& item:items) drawItem(item);
    for (const auto& item:b.counterStock) drawItem(item);
    if (!tables.empty() && !b.tableModel) b.tableModel = upload(gen::weaponTable());
    for (const auto& table : tables)
        add(b.tableModel, table.base, glm::rotate(glm::mat4(1), table.yaw, glm::vec3(0, 1, 0)));
}

void Renderer::setMilitary(const std::vector<MilitaryDraw>& draws, glm::dvec3 eye) {
    auto& b = *backend_;
    for (const auto& unit : draws) {
        const double range = glm::distance(eye, unit.at);
        const bool drone = unit.kind == MilitaryKind::Quad || unit.kind == MilitaryKind::Wing;
        const bool detailed = range < (drone ? 75. : 170.);
        auto [it, created] = b.militaryModels.try_emplace({unit.kind, unit.wreck ? 0 : unit.side, detailed});
        auto& parts = it->second;
        if (created) {
            const auto meshes = gen::militaryMeshes(unit.kind, unit.wreck ? 0 : unit.side, detailed);
            for (std::size_t i = 0; i < meshes.size(); ++i)
                if (!meshes[i].empty()) parts[i] = upload(meshes[i]);
        }
        const auto pose = gen::militaryPose(unit);
        for (int i = 0; i < pose.count; ++i) {
            const auto& joint = pose.joints[i];
            const auto& mesh = parts[std::size_t(joint.part)];
            b.actors.push_back({mesh.get(), unit.at, joint.transform, glm::vec3(1), false, false, drone ? 4.f : 9.f});
        }
    }
}

void Renderer::setInterior(const gen::InteriorPlan* plan, int detail,float visibility) {
    auto& b = *backend_;
    b.lobbyVisibility=visibility;
    if (!plan) {
        b.interior.reset();
        b.interiorPlan.reset();
        b.interiorMesh.reset();
        return;
    }
    if (b.interiorPlan && b.interiorPlan->seed == plan->seed
        && b.interiorPlan->origin == plan->origin && detail == b.interiorDetail
        && b.interiorPlan->breaches.size()==plan->breaches.size()
        && b.interiorPlan->broken.size() == plan->broken.size()) return;
    b.interiorPlan = *plan;
    b.interiorDetail = detail;
    const auto shell = gen::interiorShell(*plan, detail);
    b.reception = shell.reception;
    b.interiorMesh = upload(shell.mesh);
    const auto yaw = std::atan2(plan->front.x, plan->front.y);
    b.interior = Backend::ActorDraw{b.interiorMesh.get(), plan->origin,
        glm::rotate(glm::mat4(1), yaw, glm::vec3(0, 1, 0)), glm::vec3(1)};
}

void Renderer::setFences(const std::vector<phys::FenceDraw>& panels, const std::vector<phys::FenceHole>& holes) {
    auto& b = *backend_;
    if (b.fenceHoles.size()!=holes.size()) b.shadowSamples = {};
    b.fenceHoles = holes;
    b.fences.clear();
    for (const auto& panel : panels) {
        auto [it, created] = b.fenceModels.try_emplace({panel.windowId, panel.length, panel.height});
        if (created) it->second = upload(gen::fencePanelMesh(panel.length, panel.height,
            panel.windowId | 0x80000000u, glm::vec3(1)));
        b.fences.push_back({it->second.get(), panel.origin, panel.rot, panel.color});
    }
}

void Renderer::setBoatWake(const std::vector<BoatWake>& wake) { backend_->wake = wake; }
void Renderer::setHiddenCars(const std::vector<glm::dvec3>& slots) {
    if (backend_->hiddenCars == slots) return;
    backend_->hiddenCars = slots;
    backend_->shadowSamples = {};
}
void Renderer::setBends(const phys::PlantBends& bends) { backend_->bends = bends; }
void Renderer::setMarkers(std::vector<missions::Marker> markers) { backend_->markers = std::move(markers); }
void Renderer::setParticles(const std::vector<fx::Particle>& particles, double fireTime) {
    backend_->particles = particles;
    backend_->fireTime = float(fireTime);
}
