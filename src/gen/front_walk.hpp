#pragma once
#include "gen/cell.hpp"
#include "gen/driveway_surface.hpp"
#include "gen/garden.hpp"
#include "gen/historic_paving.hpp"
#include "gen/parcel_paving.hpp"
#include "gen/backlane_paving.hpp"
#include "gen/brownfield.hpp"
#include "gen/terrain_drape.hpp"
#include "gen/rural.hpp"
#include "gen/works.hpp"

namespace gen {
inline void planWalk(Placement& p, const town::Plot& plot, glm::dvec2 origin) {
    auto& w = p.walk;
    w.front = glm::vec2(plot.front);
    const auto delta = glm::vec2(plot.centre - origin) - p.centre;
    const float centre = glm::dot(delta, w.right());
    w.gate = {centre, float(plot.size.y * .5) + .5f + glm::dot(delta,w.front)};
    w.verge = plot.verge - .42f;
    const bool house = p.type == BuildingType::Victorian || p.type == BuildingType::Villa ||
                       p.type == BuildingType::RowHouse;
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
    if (p.cornerShop) {
        w.gate.y+=plot.verge-.8f;
        w.verge=.54f;
        w.width=float(plot.size.x*.5-.48);
        w.mouth=.91f;
    }
    if (plot.zone==grid::Zone::Industrial && !p.fuel && p.type==BuildingType::Warehouse &&
        plot.size.x>=18. && w.gate.y-p.footprint.max.y>=12.1f) {
        auto& pad=p.drive;
        pad.front=w.front;
        pad.start={0,p.footprint.max.y-.03f};
        pad.gate={0,w.gate.y-.8f};
        pad.truck=true;
        pad.width=pad.mouth=float(plot.size.x*.5)-.85f;
        w.start=pad.gate;
        w.width=w.mouth=3.55f;
    }
    if (!industrial && !plot.civic) {
        const float bend = .34f * (w.gate.y - w.start.y);
        w.gate.x = glm::clamp(centre, w.start.x - bend, w.start.x + bend);
    }
}

inline void planDrive(Placement& p, const VillaParams& house, const town::Plot& plot, glm::dvec2 origin) {
    if (house.garageWidth <= 0.f) return;
    p.garage = true;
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

inline void planSideDrive(Placement& p, float centre, float halfWidth) {
    auto& d = p.drive;
    if (d.width > 0) return;
    const auto& w = p.walk;
    const glm::vec2 side(p.forward.y, -p.forward.x);
    const auto project = [&](glm::vec2 axis) {
        const glm::vec2 weights(glm::dot(side,axis),glm::dot(p.forward,axis));
        const float mid = glm::dot(weights,p.footprint.centre());
        const float radius = .5f * glm::dot(glm::abs(weights),p.footprint.size());
        return glm::vec2(mid-radius,mid+radius);
    };
    const auto x = project(w.right());
    const float face = project(w.front).y;
    const float left = centre-halfWidth+.30f, right = centre+halfWidth-.30f;
    const float walkLeft = std::min(w.start.x-w.width,w.gate.x-w.mouth);
    const float walkRight = std::max(w.start.x+w.width,w.gate.x+w.mouth);
    const auto fit = [&](float lo, float hi, float start) {
        if (hi-lo < 2.65f || w.gate.y-start < 5.35f) return false;
        d.front = w.front;
        d.truck = true;
        d.verge = w.verge;
        d.width = d.mouth = std::min(1.62f,(hi-lo)*.5f);
        d.start = {(lo+hi)*.5f,start};
        d.gate = {d.start.x,w.gate.y};
        return true;
    };
    const float a = std::min(walkLeft,x.x)-.24f, b = std::max(walkRight,x.y)+.24f;
    const float start = std::min(face-5.8f,w.gate.y-7.25f);
    if (right-b >= a-left && fit(b,right,start)) return;
    if (fit(left,a,start)) return;
    if (p.type == BuildingType::Barn) return;
    if (right-walkRight >= walkLeft-left && fit(walkRight+.32f,right,face+.25f)) return;
    fit(left,walkLeft-.32f,face+.25f);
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

inline void driveWall(std::vector<Vertex>& out, const drape::Sample& a, const drape::Sample& b,
                      const std::vector<glm::dvec2>& band, bool start, bool end) {
    const auto on = [&](int i,int j) {
        const auto axis = band[j]-band[i];
        return std::abs(drape::cross(axis,a.point-band[i])) < 1.e-7 &&
               std::abs(drape::cross(axis,b.point-band[i])) < 1.e-7;
    };
    if (!on(0,1) && !on(2,3) && !(start && on(3,0)) && !(end && on(1,2))) return;
    const auto d = b.top.pos-a.top.pos;
    const float length = glm::length(glm::vec2(d.x,d.z));
    if (length < .0001f) return;
    const auto normal = glm::vec3(-d.z,0,d.x)/length;
    const auto corner = [&](const drape::Sample& v,float u,bool bottom) {
        auto p = v.top.pos;
        if (bottom) p.y = std::min(p.y,float(v.ground))-.08f;
        return Vertex{p,normal,{u,p.y},{.54f,.52f,.49f},std::uint32_t(Material::Concrete),0};
    };
    const auto l = corner(a,0,false), r = corner(b,length,false);
    const auto leftBase = corner(a,0,true), rightBase = corner(b,length,true);
    out.insert(out.end(),{l,leftBase,rightBase,l,rightBase,r});
}

FrontWalk carportApproach(FrontWalk w,glm::dvec2 base,const town::RoadView& streets);
double carportHeight(const FrontWalk& w,const terrain::Island& land,glm::dvec2 world,
                     float along,double ground,float slab,int lod);

inline void drawWalk(std::vector<Vertex>& out, const TerrainSurface& surface, glm::dvec2 centre,
                     const FrontWalk& w, std::uint64_t seed, int lod,
                     const terrain::Island& land, glm::dvec2 origin, float slab = 0.f,
                     Material drive = Material::Concrete, double lift = 0., bool forecourt = false, bool carport = false) {
    if (w.width <= 0) return;
    const bool farm=w.verge==0;
    const bool walk = !w.truck;
    const auto material = walk ? (farm ? Material::Concrete : Material::Paving) : drive;
    const bool tracks = material == Material::DirtTrack;
    const glm::vec3 colors[] = {{.92f,.84f,.72f},{.70f,.76f,.79f},{.81f,.54f,.39f},{.76f,.71f,.64f}};
    const auto tint = tracks ? glm::vec3(.97f,.88f,.76f) :
                      material == Material::Asphalt ? glm::vec3(1.09f,1.05f,.99f) :
                      material == Material::Paving ? colors[seed % 4] :
                      farm ? glm::vec3(.78f,.61f,.41f) : glm::vec3(.62f,.62f,.59f);
    const auto first=out.size();
    const float depth=w.gate.y-w.start.y;
    const bool medallion=forecourt && depth>9.6f && seed%3!=0;
    const float scale=medallion ? std::max(1.95f,21.5f/depth) : 0.f;
    const int steps = lod == 0 || forecourt ? 5 : 2;
    const auto point = [&](int k, float side) {
        return centre + glm::dvec2(w.at(float(std::min(k,steps))/steps,side) +
                                   (k > steps ? w.front * w.verge : glm::vec2(0)));
    };
    for (int i = 0; i <= steps-int(farm); ++i) {
        const auto band = [&](float left, float right, Material m, glm::vec3 c, double extra = 0.) {
            const std::vector<glm::dvec2> strip{point(i,left),point(i+1,left),point(i+1,right),point(i,right)};
            const auto paving = [&](glm::dvec2 p,double ground,glm::vec3 n) {
                const auto d = glm::vec2(p-centre);
                const float along = glm::dot(d,w.front);
                const auto height=carport ? carportHeight : walkHeight;
                const double h=height(w,land,origin+p,along,ground,slab,lod)+lift+extra;
                const float across=glm::dot(d,w.right());
                glm::vec2 uv(across,along);
                std::uint32_t pattern=0;
                if (forecourt && m==Material::Kerb) uv={along,across};
                else if (forecourt) {
                    pattern=0x53510000u | std::uint32_t((seed/3)%3);
                    const float x=across-w.start.x,y=along-w.start.y;
                    uv=medallion ? glm::vec2(scale*x,scale*y-5.62f) : glm::vec2(32.f+2.f*x,4.24f+2.f*y);
                }
                return Vertex{{float(p.x),float(h),float(p.y)},n,uv,c,std::uint32_t(m),pattern};
            };
            const bool apron = w.truck && !farm && i >= steps-1;
            if ((slab > 0 || apron) && m == material) {
                drape::polygon(out,surface,strip,0.,paving,[&](const auto& a,const auto& b) {
                    if (slab <= 0 && std::max(a.top.pos.y-a.ground,b.top.pos.y-b.ground) <= walkLift(lod)+.001) return;
                    driveWall(out,a,b,strip,i==0,i==steps-int(farm));
                });
            } else drape::polygon(out,surface,strip,0.,paving);
        };
        if (forecourt) {
            constexpr glm::vec3 slate(.35f,.38f,.37f);
            band(-1.f,-.952f,Material::Kerb,slate);
            band(-.952f,.952f,material,{1,1,1});
            band(.952f,1.f,Material::Kerb,slate);
            continue;
        }
        if (tracks && i < steps) {
            const float inner = .44f/w.width;
            for (float s : {-1.f,1.f}) band(s*inner,s*1.22f/w.width,material,tint);
        } else band(-1.f,1.f,material,tint);
        if (farm || lod || i == steps) continue;
        if (walk && seed % 3 != 0) {
            for (float s : {-1.f,1.f}) band(s,s*1.12f,Material::Concrete,tint*.6f);
        } else if (w.truck && w.width > 3.f && material == Material::Concrete) {
            for (float s : {-1.f,1.f}) band(.82f*s,.845f*s,Material::TrimPaint,{1.27f,.85f,.18f},.012);
        }
    }
    if (forecourt) stone::HistoricPaving::finish(out,first);
}

inline void drawDrive(std::vector<Vertex>& out, const TerrainSurface& surface, glm::dvec2 centre,
                      const Placement& p, int lod, const terrain::Island& land, glm::dvec2 origin,
                      const town::RoadView* streets) {
    const auto w=streets && p.carport!=Carport::None ? carportApproach(p.drive,centre+origin,*streets) : p.drive;
    drawWalk(out,surface,centre,w,p.seed,lod,land,origin,driveSlab(p),p.driveSurface(),
             0.,false,p.carport!=Carport::None);
}

inline bool nearWalk(glm::dvec2 p) {
    return glm::all(glm::lessThan(glm::abs(p-grid::kCellSize*.5),glm::dvec2(grid::kCellSize*.5+54.)));
}

inline void addGarageRamps(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell,
                           const TerrainSurface& surface, const std::vector<Placement>& buildings) {
    const auto origin = grid::cellOrigin(cell);
    std::optional<town::RoadView> roads;
    const auto ramps = [&](glm::dvec2 shift,const std::vector<Placement>& houses) {
        for (const auto& p : houses) {
            const auto c = shift+glm::dvec2(p.centre);
            if (!p.garage || !nearWalk(c)) continue;
            if (!roads && p.carport!=Carport::None) roads.emplace(plan.roadsNear(cell,kPaveReach));
            drawDrive(out,surface,c,p,0,plan.island(),origin,roads ? &*roads : nullptr);
        }
    };
    ramps({},buildings);
    for (int z=-1; z<=1; ++z) for (int x=-1; x<=1; ++x) {
        if (!x && !z) continue;
        const grid::CellCoord other{cell.x+x,cell.z+z};
        const auto plots = plan.plotsAt(other);
        if (std::any_of(plots.plots.begin(),plots.plots.end(),[&](const auto& ref) {
            return nearWalk(ref.plot->centre-origin);
        })) ramps(grid::cellOrigin(other)-origin,planCell(plan,other));
    }
}

inline stone::StairAprons addFrontWalks(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod,
                          const TerrainSurface& surface,const town::RoadView* roads=nullptr) {
    if (lod > 1) return {};
    stone::StairAprons aprons;
    const auto origin = grid::cellOrigin(cell);
    std::optional<town::RoadView> local;
    std::optional<stone::HistoricPaving> oldTown;
    std::vector<backlane::Site> neighbours;
    for (int z = -1; z <= 1; ++z) for (int x = -1; x <= 1; ++x) {
        const grid::CellCoord other{cell.x+x,cell.z+z};
        const auto shift = grid::cellOrigin(other) - origin;
        const auto plots = plan.plotsAt(other);
        const auto farms=farmsteadsIn(plan,other);
        for (const auto& farm : farms) {
            if (!nearWalk(farm.site-origin)) continue;
            for (const auto& pad : farm.pads())
                drawWalk(out,surface,pad.centre-origin,pad.path,farm.seed,lod,plan.island(),origin,
                         0.f,Material::Concrete,.008);
        }
        bool islandHome=false;
        plan.island().islets().nearDocks(other,[&](const terrain::Landing& dock) {
            if (grid::cellAt(dock.house.x,dock.house.y)==other) islandHome=true;
        });
        const bool outpost = std::any_of(plan.outposts().begin(), plan.outposts().end(), [&](const auto& site) {
            return grid::cellAt(site.centre.x,site.centre.y)==other;
        });
        if (farms.empty() && !outpost && !islandHome && !lakeBorderCell(plan,other) && std::none_of(plots.plots.begin(),plots.plots.end(),[&](const auto& ref) {
            return nearWalk(ref.plot->centre-origin);
        })) continue;
        const auto sites=planCell(plan,other);
        if (plots.tile && plots.tile->use==town::District::Industrial)
            for (const auto& ref:plots.plots)
                if (nearWalk(ref.plot->centre-origin) && brownfield::vacant(ref,sites))
                    brownfield::draw(out,surface,origin,*ref.plot,lod);
        for (std::size_t i=0;i<sites.size();++i) {
            const auto& p=sites[i];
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
            if (!nearWalk(c) || p.dealership()) continue;
            if (plan.showcase()==town::Showcase::None && backlane::urban(p))
                neighbours.emplace_back(p,grid::cellOrigin(other));
            if (p.outline.angular()) {
                const parcel::Paving paving{out,surface,c,p.walk.right(),p.forward,lod};
                paving.draw(p,i+1<sites.size() ? &sites[i+1] : nullptr);
            }
            if (stone::HistoricPaving::applies(p)) {
                if (!roads) roads=&local.emplace(plan.roadsNear(cell,kPaveReach));
                if (!oldTown) oldTown.emplace(plan.island(),origin,lod,plan.roads(),*roads);
                if (oldTown->draw(out,surface,c,p,&aprons)) continue;
            }
            const auto court=garden::plan(p);
            drawWalk(out,surface,c,court ? court.paving(p) : p.walk,p.seed,lod,plan.island(),origin,
                     p.fuel ? p.base : 0.f,p.worksParking() ? Material::Asphalt : Material::Concrete,0.,
                     p.cornerShop || bool(court));
            if (p.worksParking() && !lod) paintBays(out,surface,c,p);
            if (p.carport!=Carport::None && !roads) roads=&local.emplace(plan.roadsNear(cell,kPaveReach));
            if (p.drive.width>0) drawDrive(out,surface,c,p,lod,plan.island(),origin,roads);
        }
    }
    if (neighbours.size()>1) backlane::paving(out,surface,origin,neighbours,lod);
    return aprons;
}
}
