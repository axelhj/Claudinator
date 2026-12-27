#pragma once
#include "gen/cell.hpp"
#include "gen/rural.hpp"
#include "gen/terrain_drape.hpp"

namespace gen {
inline void planWalk(Placement& p, const town::Plot& plot, glm::dvec2 origin) {
    auto& w = p.walk;
    w.front = glm::vec2(plot.front);
    const auto delta = glm::vec2(plot.centre - origin) - p.centre;
    const float centre = glm::dot(delta, w.right());
    w.gate = {centre, float(plot.size.y * .5) + .5f + glm::dot(delta,w.front)};
    w.verge = plot.verge - .42f;
    const bool house = p.type == BuildingType::Victorian || p.type == BuildingType::Villa;
    w.truck = p.type == BuildingType::Warehouse || p.type == BuildingType::Barn || p.fuel;
    const bool industrial = w.truck || plot.zone == grid::Zone::Industrial;
    const auto landing = p.entry.start;
    const bool steps = p.entry.count > 0;
    glm::vec2 start(landing.x, landing.z + .3f * p.entry.count);
    if (industrial && !steps && (w.truck || p.type == BuildingType::Flex))
        start = {p.footprint.centre().x, p.footprint.max.y};
    if (!steps && (p.type == BuildingType::Civic || p.type == BuildingType::Flex))
        start = {p.footprint.centre().x, p.footprint.max.y};
    const auto from = glm::vec2(p.forward.y, -p.forward.x) * start.x + p.forward * start.y;
    w.start = {glm::dot(from,w.right()), glm::dot(from,w.front) - (p.fuel ? 0.f : .12f)};
    w.start.y = std::min(w.start.y, w.gate.y - .16f);
    w.width = house ? .80f : p.type == BuildingType::Barn ? 2.45f : 1.46f;
    if (p.type == BuildingType::Warehouse || p.fuel)
        w.width = std::max(2.f, p.footprint.size().x * .5f - .16f);
    w.mouth = w.truck ? std::min(3.55f, w.width) : w.width;
    if (p.fuel) w.mouth = w.width;
    if (!industrial && !plot.civic) {
        const float bend = .34f * (w.gate.y - w.start.y);
        w.gate.x = glm::clamp(centre, w.start.x - bend, w.start.x + bend);
    }
}

inline void planDrive(Placement& p, const VillaParams& house, const town::Plot& plot, glm::dvec2 origin) {
    if (house.garageWidth <= 0.f) return;
    const auto garage = villaBoxes(house).front();
    auto& d = p.drive;
    d.front = p.walk.front;
    d.verge = p.walk.verge;
    d.truck = true;
    const auto at = glm::vec2(p.forward.y,-p.forward.x) * (.5f*(garage.min.x+garage.max.x)) +
                    p.forward * garage.max.z;
    d.start = {glm::dot(at,d.right()), glm::dot(at,d.front)-.05f};
    d.width = .5f*house.garageWidth-.10f;
    d.mouth = std::min(d.width,2.4f);
    const float centre = glm::dot(glm::vec2(plot.centre-origin)-p.centre,d.right());
    const float edge = float(plot.size.x*.5)-d.mouth;
    d.gate = {glm::clamp(d.start.x, centre-edge, centre+edge), p.walk.gate.y};
    d.start.y = std::min(d.start.y,d.gate.y-.10f);
}

inline void planFarmWalk(Placement& p) {
    auto& w=p.walk;
    w.front=p.forward;
    w.truck=p.type==BuildingType::Barn;
    w.start=w.truck ? glm::vec2(p.footprint.centre().x,p.footprint.max.y)
                    : glm::vec2(p.entry.start.x,p.entry.start.z+.3f*p.entry.count);
    w.gate={0.f,18.f};
    w.width=w.mouth=w.truck ? 2.6f : .91f;
}

inline void drawWalk(std::vector<Vertex>& out, const TerrainSurface& surface, glm::dvec2 centre,
                     const FrontWalk& w, std::uint64_t seed, int lod,
                     const terrain::Island& land, glm::dvec2 origin, float slab = 0.f) {
    if (w.width <= 0) return;
    const bool farm=w.verge==0;
    const bool walk = !w.truck;
    const auto material = farm ? Material::Concrete : walk ? Material::Paving : Material::Concrete;
    const glm::vec3 colors[] = {{.92f,.84f,.72f},{.70f,.76f,.79f},{.81f,.54f,.39f},{.76f,.71f,.64f}};
    const auto tint = farm ? glm::vec3(.78f,.61f,.41f) : walk ? colors[seed % 4] : glm::vec3(.62f,.62f,.59f);
    const int steps = lod == 0 ? 5 : 2;
    const double lift = lod == 0 ? .032 : .095;
    const auto point = [&](int k, float side) {
        return centre + glm::dvec2(w.at(float(std::min(k,steps))/steps,side) +
                                   (k > steps ? w.front * w.verge : glm::vec2(0)));
    };
    for (int i = 0; i <= steps-int(farm); ++i) {
        const auto band = [&](float left, float right, Material m, glm::vec3 c, double y) {
            drape::polygon(out,surface,{point(i,left),point(i+1,left),point(i+1,right),point(i,right)},y,
                [&](glm::dvec2 p,double h,glm::vec3 n) {
                    const auto d = glm::vec2(p-centre);

                    const float gap = w.gate.y+w.verge-glm::dot(d,w.front);
                    if (!farm && gap<1.6f) {
                        const auto end = origin+p+glm::dvec2(w.front*gap);
                        const double kerb = town::roadHeight(land,end)+.15+(lod ? .25 : 0.);
                        h = glm::mix(kerb+.012+y-lift,h,glm::clamp(double(gap)/1.6,0.,1.));
                    }
                    if (slab > 0.f) {
                        const double t = glm::clamp(double(glm::dot(d,w.front)-w.start.y) / (w.gate.y-w.start.y),0.,1.);
                        h = glm::mix(slab+y-lift,h,t);
                    }
                    return Vertex{{float(p.x),float(h),float(p.y)},n,{glm::dot(d,w.right()),glm::dot(d,w.front)},
                                  c,std::uint32_t(m),0};
                });
        };
        band(-1.f,1.f,material,tint,lift);
        if (farm || lod || i == steps) continue;
        if (walk && seed % 3 != 0) {
            for (float s : {-1.f,1.f}) band(s,s*1.12f,Material::Concrete,tint*.6f,lift);
        } else if (w.truck && w.width > 3.f) {
            for (float s : {-1.f,1.f}) band(.82f*s,.845f*s,Material::TrimPaint,{1.27f,.85f,.18f},lift+.012);
        }
    }
}

inline void addFrontWalks(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod,
                          const TerrainSurface& surface) {
    if (lod > 1) return;
    const auto origin = grid::cellOrigin(cell);
    for (int z = -1; z <= 1; ++z) for (int x = -1; x <= 1; ++x) {
        const grid::CellCoord other{cell.x+x,cell.z+z};
        const auto shift = grid::cellOrigin(other) - origin;
        const auto plots = plan.plotsAt(other);
        const auto close = [&](glm::dvec2 p) {
            return glm::all(glm::lessThan(glm::abs(p-grid::kCellSize*.5),glm::dvec2(grid::kCellSize*.5+54.)));
        };
        const auto farms=farmsteadsIn(plan,other);
        for (const auto& farm : farms) {
            if (!close(farm.site-origin)) continue;
            const auto pad=[&](glm::dvec2 front,glm::dvec2 from,float length,float width) {
                FrontWalk w;
                w.front=front;
                w.gate.y=length;
                w.width=w.mouth=width;
                drawWalk(out,surface,from-origin,w,farm.seed,lod,plan.island(),origin);
            };

            pad(farm.side,farm.site+18.*farm.front-19.*farm.side,35.,1.95f);
            pad(farm.front,farm.site,16.05f,1.85f);
        }
        if (farms.empty() && std::none_of(plots.plots.begin(),plots.plots.end(),[&](const auto& ref) {
            return close(ref.plot->centre-origin);
        })) continue;
        if (const auto* studio = plan.studioAt(other)) {
            const auto& plot = plan.plots()[std::size_t(studio->plot)];
            FrontWalk path;
            path.front = plot.front;
            path.start.y = float(studio->halfD);
            path.gate.y = float(plot.size.y*.5+.5);
            path.verge = plot.verge-.42f;
            path.width = path.mouth = 1.65f;
            drawWalk(out,surface,studio->centre-origin,path,plot.seed,lod,plan.island(),origin);
        }
        for (const auto& p : planCell(plan,other)) {
            const auto c = shift + glm::dvec2(p.centre);
            if (p.mownLawn()) {
                const auto half = p.lawnHalf();
                const glm::dvec2 x(p.walk.right()*half.x), z(p.walk.front*half.y);
                drape::polygon(out,surface,{c-x-z,c+x-z,c+x+z,c-x+z},.009,
                    [](glm::dvec2 q, double y, glm::vec3 normal) {
                        return Vertex{{float(q.x),float(y),float(q.y)}, normal, {0,0},
                                      {.76f,1.10f,.86f}, std::uint32_t(Material::Ground),0};
                    });
            }
            if (!close(c)) continue;
            drawWalk(out,surface,c,p.walk,p.seed,lod,plan.island(),origin,p.fuel ? p.base : 0.f);
            if (p.drive.width>0) drawWalk(out,surface,c,p.drive,p.seed,lod,plan.island(),origin,p.base+.025f);
        }
    }
}
}
