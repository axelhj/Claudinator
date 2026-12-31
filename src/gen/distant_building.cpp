#include "gen/distant_building.hpp"
#include "gen/roof_finish.hpp"

#include <algorithm>

namespace gen {


void addDistantBuilding(MeshBuilder& m, const Placement& p, const BuildingParams& model) {
    if (p.facility==Facility::Headquarters || p.outline.angular() || p.desert || p.cottage || p.stone != StoneHouse::None) { generateBuilding(m, model, 2); return; }
    float h = 0.0f, rise = 0.0f;
    Surface wall{Material::Concrete}, roof{Material::Concrete};
    const FacadeSpec* spec = nullptr;
    const auto facade = [&](const FacadeSpec& f) { spec = &f; h = facadeHeight(f); wall = f.wall; };
    switch (p.type) {
        case BuildingType::HighRise:
            generateBuilding(m, model, 2);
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
    if (spec) {
        const auto walls = footprintWalls(p.footprint.min, p.footprint.max, 0);
        for (int face = 0; face < 4; ++face)
            buildFacade(m, walls[std::size_t(face)], *spec, face, 2);
        if (rise <= .1f) {
            m.surface = wall;
            const float top = facadeHeight(*spec);
            if (h>top && (p.type==BuildingType::Office || p.type==BuildingType::Loft) && accessibleRoof(model.office)) {
                const auto stairs=stairFootprint(p.footprint,false,model.office.seed,spec->groundHeight);
                m.box({centre.x,(h+top)*.5f,centre.y},{half.x,(h-top)*.5f,half.y},kNoBottom & ~kTop);
                rooftop::distantDeck(m,model.office,p.footprint,stairs,h);
            } else if (h > top) m.box({centre.x, (h+top)*.5f, centre.y}, {half.x, (h-top)*.5f, half.y}, kNoBottom);
            else m.quad({centre.x, h, centre.y}, {0, 0, half.y}, {half.x, 0, 0});
        }
    } else {
        m.box({centre.x, h * .5f, centre.y}, {half.x, h * .5f, half.y}, kNoBottom);
    }
    if (rise > .1f) {
        m.surface = roof;
        m.gableRoof(p.footprint.min, p.footprint.max, h, rise, half.x > half.y, 0.0f, &wall);
    }
}


}                  
