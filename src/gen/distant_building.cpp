#include "gen/distant_building.hpp"

#include <algorithm>

namespace gen {


static void addDistantTower(MeshBuilder& m, const HighRiseParams& tower) {
    const auto block = [&](Footprint box, const FacadeSpec& facade, float y, float crown) {
        const auto walls = footprintWalls(box.min, box.max, y);
        const float h = facadeHeight(facade);
        m.surface = facade.wall;
        for (int face = 0; face < 4; ++face) {
            const auto& [frame, width] = walls[std::size_t(face)];
            const auto bays = repeatAlong(width, facade.bay);
            m.windowId = paintedFacadeId(bays.step, facade.floorHeight, facade.a, unsigned(rng::hash(facade.seed, face)));
            const float bay = float((m.windowId >> 22) & 127u) * .1f;
            const float row = float((m.windowId >> 16) & 63u) * .1f;
            const glm::vec2 uv(bay * bays.count, row * facade.floors);
            m.quad(frame.at(0, 0), frame.at(width, 0), frame.at(width, h), frame.at(0, h),
                   {0, 0}, {uv.x, 0}, uv, {0, uv.y});
        }
        m.windowId = 0;
        const auto c = box.centre(), r = box.size() * .5f;
        m.box({c.x, y + h + crown * .5f, c.y}, {r.x, crown * .5f, r.y}, kNoBottom);
        return y + h;
    };
    float base = 0.0f;
    if (tower.podium) base = block(tower.box, tower.podiumFacade, base, .35f);
    FacadeSpec floor = tower.tower;
    floor.floors = tower.floors;
    floor.groundHeight = tower.podium ? floor.floorHeight : 5.0f;
    floor.seed = rng::hash(tower.seed, 10);
    const auto shaft = tower.podium ? tower.box.inset(tower.towerInset) : tower.box;
    const auto& walls = tower.tower;
    block(shaft, floor, base, tower.crown == Crown::Flat ? .7f :
          std::min(tower.crownHeight, 2.0f * walls.floorHeight));
}

void addDistantBuilding(MeshBuilder& m, const Placement& p) {
    const auto model = randomBuilding(p.type, p.seed, p.lot, 0);
    float h = 0.0f, rise = 0.0f;
    Surface wall{Material::Concrete}, roof{Material::Concrete};
    const auto facade = [&](const FacadeSpec& f) { h = facadeHeight(f); wall = f.wall; };
    switch (p.type) {
        case BuildingType::HighRise:
            addDistantTower(m, model.highRise);
            return;
        case BuildingType::Victorian:
            facade(model.victorian.facade);
            rise = .5f * model.victorian.pitch * std::min(p.footprint.size().x, p.footprint.size().y);
            roof = model.victorian.roofSurface;
            break;
        case BuildingType::Villa:
            facade(model.villa.facade);
            rise = .5f * model.villa.pitch * model.villa.box.size().y;
            roof = model.villa.roof;
            break;
        case BuildingType::Office: case BuildingType::Loft:
            facade(model.office.facade);
            h += model.office.parapet;
            break;
        case BuildingType::Warehouse:
                                                                          
                                                                     
                                                                   
            h = model.warehouse.height - 0.20f;
            wall = model.warehouse.cladding;
            roof = {Material::Concrete, {0.6f, 0.6f, 0.58f}};
            break;
        case BuildingType::Flex:
            h = model.flex.hallHeight;
            wall = model.flex.cladding;
            break;
        default:
            generateBuilding(m, model, 2);
            return;
    }
    const auto centre = p.footprint.centre(), half = p.footprint.size() * .5f;
    m.surface = wall;
    if (p.type == BuildingType::Warehouse) {
        m.box({centre.x, h * 0.5f, centre.y}, {half.x, h * 0.5f, half.y}, kNoBottom & ~kTop);
        m.surface = roof;
        m.quad({centre.x, h, centre.y}, {0, 0, half.y}, {half.x, 0, 0});
        return;
    }
    m.windowId = paintedFacadeId(4.0f, 3.2f, defaultWindow(WindowKind::Punched), unsigned(p.seed));
    m.box({centre.x, h * .5f, centre.y}, {half.x, h * .5f, half.y},
          rise > .1f ? kLeft | kRight | kFront | kBack : kNoBottom);
    m.windowId = 0;
    if (rise > .1f) {
        m.surface = roof;
        m.gableRoof(p.footprint.min, p.footprint.max, h, rise, half.x > half.y, 0.0f, &wall);
    }
}


}                  
