#pragma once

#include "gen/placement.hpp"
#include "gen/parcel_geometry.hpp"
#include "gen/historic_steps.hpp"
#include "gen/terrain_drape.hpp"

namespace gen {

// Only lower a footing when the rendered hillside actually dips under it.
// Clip suspect terrain triangles to the pad so a neighbouring ravine cannot
// drag the foundation down to its own bottom.
inline float foundationBottom(const Placement& p, const TerrainSurface* surface) {
    float bottom = p.footing;
    if (!surface || surface->quadOffsets.empty()) return bottom;
    const auto& g = *surface;
    const glm::dvec2 front(p.forward), right(front.y,-front.x);
    const auto& f = p.footprint;
    const auto centre = glm::dvec2(p.centre) + right*double(f.centre().x) + front*double(f.centre().y);
    const auto u = right*(.5*f.size().x + .08), v = front*(.5*f.size().y + .08);
    const auto extent = glm::abs(u) + glm::abs(v);
    const auto index = [&](glm::dvec2 q) { return glm::clamp(glm::ivec2(glm::floor(q/g.step)),0,g.n-1); };
    const auto lo = index(centre-extent), hi = index(centre+extent);
    for (int j=lo.y; j<=hi.y; ++j) for (int i=lo.x; i<=hi.x; ++i) {
        const auto quad = std::size_t(j*g.n+i);
        for (auto k=g.quadOffsets[quad]; k<g.quadOffsets[quad+1]; k+=3) {
            const auto& a = g.vertices[k].pos;
            const auto& b = g.vertices[k+1].pos;
            const auto& c = g.vertices[k+2].pos;
            if (std::min({a.y,b.y,c.y}) >= bottom+.04f) continue;
            const glm::dvec2 x(a.x,a.z), y(b.x,b.z), z(c.x,c.z);
            const double area = drape::cross(y-x,z-x);
            if (std::abs(area) < 1e-8) continue;
            auto cut = drape::clip({centre-u-v,centre+u-v,centre+u+v,centre-u+v},x,y,area);
            cut = drape::clip(cut,y,z,area);
            cut = drape::clip(cut,z,x,area);
            for (auto q : cut) {
                const double s = drape::cross(q-x,z-x)/area, t = drape::cross(y-x,q-x)/area;
                bottom = std::min(bottom,float(a.y + s*(b.y-a.y) + t*(c.y-a.y)) - .08f);
            }
        }
    }
    return bottom;
}

void supportTurret(MeshBuilder& m, const VictorianParams& p, int lod, float bottom);
void supportPorch(MeshBuilder& m, const VillaParams& p, int lod, float bottom);

// Closed solids come from the same structural shapes as the house. Recessed
// doors, shop glass, narrow frame strips and facade LOD no longer create gaps.
inline void foundation(MeshBuilder& m, const Placement& p, const BuildingParams& model,
                       int lod, bool simplified, float bottom) {
    if (bottom >= 0.f) return;
    m.windowId = 0;
    m.surface = p.cottage ? Surface{Material::Brick,{.46f,.34f,.28f}}
                          : Surface{Material::Concrete,{.72f,.68f,.62f}};
    if (p.outline.angular()) {
        const auto r=p.outline.ring(p.footprint.min,p.footprint.max);
        parcel::prism(m,r,r.count,bottom,0);
        return;
    }
    const auto slab = [&](Footprint box) {
        const auto c=box.centre(), d=box.size();
        if (d.x > 0 && d.y > 0)
            m.box({c.x, bottom*.5f, c.y}, {d.x*.5f,-bottom*.5f,d.y*.5f});
    };
    const auto support = [&](const std::vector<LocalBox>& parts) {
        for (const auto& b : parts)
            if (b.min.y <= .001f)
                slab({{b.min.x,b.min.z},{b.max.x,b.max.z}});
    };
    if (simplified && !p.cottage && !p.desert && (p.type == BuildingType::Villa || p.type == BuildingType::Victorian ||
                                    p.type == BuildingType::Warehouse || p.type == BuildingType::Flex)) {
        slab(p.footprint);
        return;
    }
    if (model.type==BuildingType::Loft && model.office.historic) {
        m.surface={Material::Concrete,model.office.facade.groundWall.tint*.742f};
        if (!simplified && lod<2)
            m.windowId=0x5A000000u | unsigned(p.seed&0x7fff00u) | 126u;
        slab(p.footprint);
        m.windowId=0;
        if (!simplified) stone::historic::cellar(m,model.office,bottom,lod);
        return;
    }
    switch (p.type) {
        case BuildingType::Villa:
            slab(model.villa.box);
            support(villaBoxes(model.villa));
            if (!p.cottage && !p.desert) supportPorch(m,model.villa,lod,bottom);
            break;
        case BuildingType::Victorian:
            slab(model.victorian.box.inset(-.05f));
            support(porchBoxes(model.victorian));
            if (model.victorian.turret) supportTurret(m,model.victorian,lod,bottom);
            break;
        case BuildingType::Warehouse:
            slab(model.warehouse.hall);
            slab(model.warehouse.annex);
            break;
        case BuildingType::Flex: {
            auto office = model.flex.box;
            office.min.y = office.max.y - model.flex.officeDepth;
            auto hall = model.flex.box;
            hall.min.x += .5f;
            hall.max.x -= .5f;
            hall.max.y = office.min.y;
            slab(hall);
            slab(office);
            break;
        }
        case BuildingType::Civic: support(civicBoxes(model.civic)); break;
        case BuildingType::Barn: slab(model.barn.box.inset(-.04f)); break;
        case BuildingType::Shed:
            if (model.shed.carport) support(carportBoxes(model.shed));
            else slab(model.shed.box);
            break;
        default: slab(p.footprint); break;
    }
}
}
