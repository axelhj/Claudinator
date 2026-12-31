#pragma once

#include "views.hpp"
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
    const auto search=[&](glm::dvec2 anchor) {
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
                    if (name == "corporate" && (p->floors.front().top < 7.f ||
                        gen::interiorLayout(*p,0).reception.z<=0.f)) continue;
                    if (name == "tower-deck" && !p->roofParapet) continue;
                    if (name.starts_with("office-") && gen::sharedOffice(*p, 1) != (name == "office-shared")) continue;
                    if (name=="house-stairs" && (!p->stairs || !p->enclosed)) continue;
                    const double d = glm::distance(anchor, glm::dvec2(p->origin.x, p->origin.z));
                    if (d < best) nearest = std::move(p), best = d;
                }
            }
    };
    search({view.pos.x,view.pos.z});
    if (officeView(name) && !nearest) {
        search(plan.startCentre());
        for (const auto& core:plan.metro().metros()) {
            if (nearest) break;
            search(core.centre);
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

}
