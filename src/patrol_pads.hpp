#pragma once

#include "gen/aircraft.hpp"
#include "gen/colliders.hpp"
#include "physics.hpp"

#include <algorithm>
#include <array>

namespace town {

// The active interior replaces the building hull. Parked aircraft have a
// separate lifetime so they remain solid on the roof until dispatched.
struct PatrolPads {
    const Precinct* site=nullptr;
    std::array<std::vector<JPH::BodyID>,2> bodies{};

    void bind(const Plan& plan,const std::vector<gen::Placement>& buildings) {
        for (const auto& b:buildings) {
            if (b.facility!=gen::Facility::Headquarters) continue;
            for (const auto& p:plan.precincts()) if (p.seed==b.seed) {
                site=&p;
                return;
            }
        }
    }

    int index(JPH::BodyID id) const {
        for (int pad:{0,1}) {
            const auto& ids=bodies[pad];
            if (std::find(ids.begin(),ids.end(),id)!=ids.end()) return pad;
        }
        return -1;
    }

    void clear(phys::World& world) const {
        for (const auto& ids:bodies) world.remove(ids);
    }

    template<class Available>
    void update(phys::World& world,Available parked) {
        if (!site) return;
        for (int pad:{0,1}) {
            auto& ids=bodies[pad];
            if (!parked(*site,pad)) {
                if (ids.empty()) continue;
                world.remove(ids);
                ids.clear();
                continue;
            }
            if (!ids.empty()) continue;
            const auto spec=gen::craftSpec(gen::Craft::PoliceHeli);
            gen::CellColliders scene;
            scene.cell=site->cell();
            const auto origin=grid::cellOrigin(scene.cell);
            const auto pos=site->pad(pad)-glm::dvec3(origin.x,0,origin.y);
            const auto add=[&](glm::vec3 centre,glm::vec3 half) {
                const auto offset=site->right()*double(centre.x)+site->front*double(centre.z);
                const auto at=pos+glm::dvec3(offset.x,centre.y,offset.y);
                scene.boxes.push_back({glm::vec3(at),half,glm::vec2(site->front)});
            };
            add(spec.hullCentre,spec.hullHalf);
            add(spec.wingCentre,spec.wingHalf);
            add(spec.prop,{gen::kRotorRadius,.032f,.13f});
            add({0,2.18f,-6.8f},{.16f,.48f,.33f});
            for (float side:{-1.f,1.f}) add({side,.14f,.22f},{.067f,.135f,1.48f});
            ids=world.addStatic(scene);
        }
    }
};

}
