#pragma once
#include "views.hpp"
#include "gen/interior.hpp"

namespace views {
inline bool workplaceView(std::string_view name) {
    return name == "town-hall" || name == "warehouse-inside" || name == "workshop" ||
           name == "remote-barracks" || name == "bunks" || name == "news-studio";
}

inline View workplaceEntrance(View view, const town::Plan& plan) {
    const std::string_view name = view.name;
    if (name == "remote-barracks" || name == "bunks" || name == "news-studio") {
        const bool news = name == "news-studio";
        if (news ? !plan.station() : plan.outposts().size() < 2) return view;
        const auto at = news ? plan.station()->centre : plan.outposts().front().centre;
        const auto cell = grid::cellAt(at.x,at.y);
        for (const auto& b : gen::planCell(plan,cell)) {
            if (b.facility == gen::Facility::None ||
                glm::distance(grid::cellOrigin(cell) + glm::dvec2(b.centre),at) > .001) continue;
            const auto p = gen::interiorPlan(b,grid::cellOrigin(cell));
            if (!p) continue;
            const auto pose = [&](glm::vec3 local) {
                const auto a = p->world(local);
                return glm::vec3(a.x,a.y-plan.island().ground({a.x,a.z}),a.z);
            };
            if (name == "remote-barracks") {
                const auto other = plan.outposts()[1].centre;
                const float mid = p->local({other.x,0.,other.y}).x*.5f;
                view.pos = pose({mid+9.f,11.f,34.f});
                view.target = pose({mid,2.4f,0});
            } else {
                view.pos = pose(p->door + glm::vec3(0,1.65f,.85f));
                view.target = pose(p->door + glm::vec3(0,1.65f,-1.f));
            }
            return view;
        }
        return view;
    }
    const auto type = name == "town-hall" ? gen::BuildingType::Civic :
                      name == "workshop" ? gen::BuildingType::Flex : gen::BuildingType::Warehouse;
    for (const auto& plot : plan.plots()) {
        if (plot.civic != (type == gen::BuildingType::Civic) || plot.flex != (type == gen::BuildingType::Flex)) continue;
        if (type == gen::BuildingType::Warehouse && plot.zone != grid::Zone::Industrial) continue;
        const auto cell = grid::cellAt(plot.centre.x, plot.centre.y);
        for (const auto& b : gen::planCell(plan, cell)) {
            if (b.type != type || b.fuel) continue;
            const auto p = gen::interiorPlan(b, grid::cellOrigin(cell));
            if (!p || (type == gen::BuildingType::Warehouse && p->hall->officeFace >= 0)) continue;
            const auto pose = [&](float z) {
                const auto a = p->world({p->door.x, p->door.y + 1.65f, z});
                return glm::vec3(a.x, a.y - plan.island().ground({a.x, a.z}), a.z);
            };
            view.pos = pose(b.footprint.max.y + .85f);
            view.target = pose(p->door.z - 1);
            return view;
        }
    }
    return view;
}

inline void showWorkplace(Camera& camera, const gen::InteriorPlan& p) {
    if (p.facility != gen::Facility::None && p.stairs && p.floors.size() > 1) {
        const bool news = p.facility == gen::Facility::Newsroom;
        const float side = p.stairs->centre().x > 0.f ? -1.f : 1.f;
        const float y = p.floors[1].base;
        camera.place(p.world(news ? glm::vec3(-.7f*side,y+1.86f,5.6f) : glm::vec3(.6f*side,y+1.75f,3.98f)));
        camera.lookAt(p.world(news ? glm::vec3(3.f*side,y+1.33f,-2.f) : glm::vec3(.93f*side,y+1.32f,-2.16f)));
    } else if (p.hall) {
        const auto b = p.hall->bounds;
        camera.place(p.world({b.min.x + .9f, 1.67f, b.max.y - .88f}));
        camera.lookAt(p.world({b.centre().x, 1.9f, b.centre().y}));
    } else {
        camera.place(p.world(p.door + glm::vec3(0, 1.65f, -1.5f)));
        camera.lookAt(p.world({p.door.x, p.door.y + 1.42f, p.floors.front().bounds.min.y}));
    }
}

} // namespace views
