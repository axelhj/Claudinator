#include "district_field.hpp"
#include "gen/far_terrain.hpp"
#include "terrain_lod.hpp"
#include "gen/quarry_mesh.hpp"

#include "gen/airfield.hpp"
#include "gen/cell.hpp"
#include "gen/city_ground.hpp"
#include "gen/lake_surface.hpp"
#include "gen/river_surface.hpp"
#include "gen/metro_skyline.hpp"
#include "gen/distant_building.hpp"
#include "gen/distant_forest.hpp"
#include "regional_style.hpp"
#include "rng.hpp"

#include "gen/forest.hpp"
#include "gen/meadow.hpp"
#include "gen/terrain_drape.hpp"
#include "noise.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace world {
namespace {



std::optional<float> skylineBase(const gen::TerrainSurface& surface, glm::dvec2 p) {
    const auto cell = glm::ivec2(p/surface.step);
    if (cell.x<0 || cell.y<0 || cell.x>=surface.n || cell.y>=surface.n) return {};
    const auto q = std::size_t(cell.y*surface.n + cell.x);
    const auto point = [&](std::size_t k) {
        const auto v = surface.vertices[k].pos;
        return glm::dvec2(v.x,v.z);
    };
    for (auto k=surface.quadOffsets[q]; k<surface.quadOffsets[q+1]; k+=3) {
        const auto a=point(k), b=point(k+1)-a, c=point(k+2)-a;
        const double det=gen::drape::cross(b,c);
        if (std::abs(det)<1.e-8) continue;
        const double u=gen::drape::cross(p-a,c)/det, v=gen::drape::cross(b,p-a)/det;
        if (u<0 || v<0 || u+v>1.) continue;
        const auto& m=surface.vertices;
        return float((1.-u-v)*m[k].pos.y + u*m[k+1].pos.y + v*m[k+2].pos.y);
    }
    return {};
}

int skylineRows(town::District district) {
    switch (district) {
        case town::District::Downtown: return 5;
        case town::District::Midtown: case town::District::InnerResidential: return 4;
        case town::District::Commercial: case town::District::Industrial: return 3;
        case town::District::Upscale: case town::District::Suburb: return 2;
        default: return 0;
    }
}

gen::BuildingType skylineType(town::District district, int index) {
    if (district == town::District::Downtown && index%3 != 1) return gen::BuildingType::HighRise;
    if (district == town::District::Midtown && index%5 == 0) return gen::BuildingType::HighRise;
    if (district == town::District::Industrial) return gen::BuildingType::Warehouse;
    if (district == town::District::Upscale || district == town::District::Suburb) return gen::BuildingType::Villa;
    if (index % 2 == 0) return gen::BuildingType::Office;
    return gen::BuildingType::Loft;
}

glm::vec2 skylineLot(gen::BuildingType type) {
    switch (type) {
        case gen::BuildingType::HighRise: return {54.0f, 49.0f};
        case gen::BuildingType::Warehouse: return {95.0f, 75.0f};
        case gen::BuildingType::Villa: return {42.0f, 42.0f};
        case gen::BuildingType::Loft: return {54.0f, 46.0f};
        default: return {65.0f, 58.0f};
    }
}

void addMetroMasses(std::vector<Vertex>& out, const town::Plan& plan, const FarTile& tile,
                    const gen::TerrainSurface& surface) {
    const glm::dvec2 origin = tile.origin();
    const auto firstCell = town::layoutAt(origin);
    const int blocks = int(kFarTile[std::size_t(tile.level)] / town::kLayoutSize);
    MeshBuilder mesh(out);
    for (int z=0; z<blocks; ++z) for (int x=0; x<blocks; ++x) {
        const auto* district = plan.metro().tile(firstCell+glm::ivec2(x,z));
        if (!district) continue;
        const auto centre = town::layoutCentre(district->cell);
        const auto& city=plan.metro().metros()[district->metro];
        const bool mediterranean=town::mediterraneanSun(plan,city.centre)>.5f;
        const town::DistrictField field(plan.metro(),*district);
        const bool market=plan.frame().jungle();
        const int maximum=market ? 3 : 5;
        const auto salt=rng::hash(plan.seed(),0xC17A,district->cell.x,district->cell.y);
        // Keep the same irregular group positions across both far levels.
        // Sample density from the district at each group, including those
        // spilling in from a neighbouring business centre.
        std::array<glm::dvec2,25> groups;
        int n=0;
        for (int i=0; i<maximum*maximum; ++i) {
            Rng placement(rng::hash(salt,i));
            glm::dvec2 block;
            for (int attempt=0;attempt<6;++attempt) {
                block=centre+glm::dvec2{placement.uniform(-932.f,932.f),placement.uniform(-932.f,932.f)};
                if (std::none_of(groups.begin(),groups.begin()+n,[&](auto q){
                    return glm::distance(q,block)<205.;
                })) break;
            }
            groups[n++]=block;
            const auto use=field.sample(block).dominant;
            const int rows=std::min(skylineRows(use),maximum);
            if (i>=rows*rows) continue;
            const bool secondary=town::layoutAt(city.centre)!=district->cell;
            auto type=skylineType(use,i);
            if (mediterranean && type!=gen::BuildingType::Villa &&
                (use==town::District::Midtown || use==town::District::InnerResidential ||
                 (use==town::District::Downtown && i%(secondary ? 2 : 4)!=0))) type=gen::BuildingType::Loft;
            if (market && type!=gen::BuildingType::Warehouse)
                type=use==town::District::Downtown && i%3==1 ? gen::BuildingType::Loft : gen::BuildingType::Villa;
            const bool homes=type==gen::BuildingType::Villa;
            if (homes && tile.level>1) continue;
            if (plan.metro().builtCoverage(block)<.2f || plan.parkCoverage(block)>.55f ||
                plan.waterReserved(block,homes ? 105. : 48.) || plan.onAirfield(block,120.)) continue;
            const float angle = placement.uniform(0.f,3.14159265f);
            const glm::vec2 forward(std::sin(angle),std::cos(angle)), right(forward.y,-forward.x);
            for (int j=0; j<(homes ? 5 : 1); ++j) {
                const auto at = block + glm::dvec2(right)*(homes ? 41.*(j-2) : 0.);
                const auto base = skylineBase(surface,at-origin);
                if (!base || *base<2.f) continue;
                const std::uint64_t seed = rng::hash(salt,0xC17B,i,j);
                const glm::vec2 half = skylineLot(type) * 0.5f;
                const gen::Footprint lot{-half, half};
                gen::Placement building;
                building.mediterranean=mediterranean || (market && type==gen::BuildingType::Loft);
                if (market && type==gen::BuildingType::Loft) building.rowFloors=std::uint8_t(2+seed%2);
                building.type = type;
                building.seed = seed;
                building.lot = lot;
                auto model=building.model();
                if (plan.frame().desert() && homes) {
                    // Match the flat white roofs without building courtyards
                    // and watch towers for a group only a few pixels wide.
                    model.villa.pitch=0;
                    model.villa.facade.wall={Material::Concrete,{.93f,.84f,.68f}};
                    model.villa.facade.floors=2+int(seed%2);
                }
                building.footprint = gen::footprintOf(model);
                building.forward = forward;

                const std::size_t first = out.size();
                gen::addDistantBuilding(mesh,building,model);
                const glm::vec2 local(float(at.x - origin.x), float(at.y - origin.y));
                for (std::size_t v = first; v < out.size(); ++v) {
                    const glm::vec3 p = out[v].pos;
                    const glm::vec2 xz = local + right * p.x + building.forward * p.z;
                    out[v].pos = {xz.x, p.y + *base - (p.y<.01f ? 3.f : 0.f), xz.y};
                    const glm::vec3 n = out[v].normal;
                    out[v].normal = {right.x * n.x + building.forward.x * n.z, n.y,
                                     right.y * n.x + building.forward.y * n.z};
                }
            }
        }
    }
}

}              

std::optional<glm::vec3> farCropTint(const town::Plan& plan, glm::dvec2 p) {
    if (plan.island().desert() || !plan.farmland(p)) return std::nullopt;
    if (plan.frame().streaming && plan.island().shore(p)<205.) return std::nullopt;
    const auto farm = plan.farmAt(p);
    const auto field = farm.fieldOf(p);
    const auto crop = town::cropOf(farm, field);
    if (crop == town::Crop::Pasture || !farm.contains(field, p)) return std::nullopt;
    constexpr glm::vec3 grass{0.11f, 0.156f, 0.056f};
    return glm::mix(glm::vec3(1.f), town::cropColour(crop) * .79f / grass, .77f);
}

glm::vec3 farTint(const town::Plan& plan, glm::dvec2 p, float& forest, double pitch) {
    if (plan.island().desert()) {
        forest=0.f;
        auto tint=plan.island().desertTint(p);
        if (pitch>64.) tint.g*=float(64./pitch);
        return tint;
    }
    const auto site = gen::canopyAt(plan, p);
    forest = site.density;
    if (pitch > 64.0) {
                                                                             
                                                                       
        forest *= 2.0f;
        for (const glm::dvec2 offset : {glm::dvec2(-1, -1), {-1, 1}, {1, -1}, {1, 1}})
            forest += gen::canopyCoverage(plan, p + offset * (pitch * 0.32));
        forest /= 6.0f;
    }
    glm::vec3 tint = glm::mix(glm::vec3(1.0f), gen::kHeathTint, float(plan.land(p).heath));
    if (const auto crop = farCropTint(plan, p)) tint = *crop;
    else tint *= gen::regionalTint(plan,p) * gen::meadowTint(site.opening);
    if (plan.island().nearRiver(p, 48.0))
        tint *= gen::riverbankTint(plan.island().watershed(), p, plan.island().ground(p));
    return tint;
}

static const terrain::Quarry* quarryIn(const terrain::Island& land,const FarTile& t) {
    if (!land.quarries() || t.level>1) return nullptr;
    const auto lo=t.origin(),hi=lo+kFarTile[std::size_t(t.level)];
    for (const auto& q:land.quarries()->all())
        if (glm::distance(q.centre,glm::clamp(q.centre,lo,hi))<=q.reach()) return &q;
    return nullptr;
}

int farTerrainQuads(const terrain::Island& land, const FarTile& t) {
    if (t.level > 2) return kFarQuads;
    const auto lo = t.origin();
    const double size = kFarTile[std::size_t(t.level)];
    const auto hi = lo + size;
    if (t.level <= 1) {
        const auto& mountain = land.massif();
        if (mountain.placed) {
            const double range = glm::distance(mountain.summit, glm::clamp(mountain.summit, lo, hi));
            if (range < terrain::Massif::kReach) return kFarQuads * (t.level == 1 && range < 4200. ? 8 : 4);
        }
        if (quarryIn(land,t)) return kFarQuads*4;
        bool river=false;
        land.watershed().visit(lo-100.,hi+100.,[&](std::size_t,const auto& r) {
            if (t.level && r.kind==terrain::Watercourse::Stream && r.from.halfWidth<8.) return;
            const double margin=r.from.halfWidth+100.;
            if (glm::distance(r.from.position,glm::clamp(r.from.position,lo,hi))<=margin) river=true;
        });
        if (river) return kFarQuads*4;
    }

    const int steps=t.level==0 ? 4 : 8;
    const terrain::ReliefSurvey survey(land,lo,size,steps);
    const double low=survey.low,high=survey.high,relief=high-low;
    const double bend=survey.bend/(size/steps);
    if (land.desert() && t.level==0 && high>0. && low<920. && relief>6.)
        return (relief>20. ? 4 : 2)*kFarQuads;
    // Spend triangles on the silhouette. At the outer two ranges
    // nearly planar slopes can use the coarse grid even above snow.
    if (t.level == 2) return high>350. && relief>350. && bend>.065 ? 2*kFarQuads : kFarQuads;
    if (low<4. && high>1. && std::abs(land.shore(lo+size*.5))<size && high<160.)
        return kFarQuads*2;
    if (high>450. && bend<.065) return kFarQuads;
    if (high>450. && !t.level && bend>.52 && relief>size*.15) return 4*kFarQuads;
    if (high>450. && t.level && bend<.2) return 2*kFarQuads;
    // Keep broad upland plateaus cheap. Reserve the densest grid for
    // ranges that rise abruptly from low ground and tall distant peaks.
    if (relief > size * .15 && (t.level || low < high * .2)) return 4 * kFarQuads;
    if (high > 450. || (high > 160. && relief > (t.level ? 300. : 140.))) return 2 * kFarQuads;
    return kFarQuads;
}

std::vector<Vertex> farTerrain(const town::Plan& plan, const FarTile& t, const Ruins* ruins) {
    std::vector<Vertex> out;
    const double size = kFarTile[std::size_t(t.level)], step = size / kFarQuads;
    const int quads = farTerrainQuads(plan.island(), t);
    constexpr double pitch[] = {gen::kTerrainEdgePitch, 64., 512., 0.};
    gen::TerrainSurface surface(out, quads, size);
    gen::addTerrainPatch(out, plan.island(), t.origin(), size, quads, t.level ? 200.f : 60.f,
                         0., nullptr, !t.level, &surface, 1, false, pitch[t.level]);
    if (out.empty()) return out;
                                                                      
    struct Look {
        glm::vec3 tint;
        float paved, forest;
    };
    std::unordered_map<std::uint64_t, gen::CityGround> groundByCell;
    const auto paving = [&](glm::dvec2 p) {
        const auto& metro=plan.metro();
        if (t.level!=0) {
            const auto* tile=metro.tile(town::layoutAt(p));
            if (!tile || plan.waterReserved(p,step*.3)) return 0.f;
            return metro.builtCoverage(p)*town::DistrictField(metro,*tile).sample(p).intensity;
        }
        const bool district=gen::pavedDistrict(metro.district(p));
        const auto cell = grid::cellAt(p.x, p.y);
        if (!district && !town::cityAt(plan.hoods(), plan.region(p), p) && plan.plotsIn(cell).empty())
            return 0.0f;
        const auto& ground = groundByCell.try_emplace(grid::key(cell), plan, cell).first->second;
        return ground.paved(p);
    };
    std::vector<Look> looks(std::size_t(kFarQuads + 1) * (kFarQuads + 1));
    for (int j = 0; j <= kFarQuads; ++j)
        for (int i = 0; i <= kFarQuads; ++i) {
            const glm::dvec2 p = t.origin() + glm::dvec2(i, j) * step;
            float forest = 0.0f;
            const glm::vec3 tint = plan.island().desert() || plan.island().shore(p) > 0.0 ? farTint(plan, p, forest, step) : glm::vec3(1.0f);
            const double elevation = plan.island().ground(p);
            if (elevation < 2.5) forest = 0.0f;
            const float pave = elevation > 1.8 ? paving(p) : 0.0f;
            looks[std::size_t(j * (kFarQuads + 1) + i)] = {tint, pave, forest * (1.0f - pave)};
        }
    const auto mixLook = [](const Look& a, const Look& b, float t) {
        return Look{glm::mix(a.tint, b.tint, t), glm::mix(a.paved, b.paved, t), glm::mix(a.forest, b.forest, t)};
    };
    const auto look = [&](int x, int z) -> const Look& { return looks[std::size_t(z * (kFarQuads + 1) + x)]; };
    const auto sample=[&](int x,int z,glm::vec2 f) {
        return mixLook(mixLook(look(x,z),look(x+1,z),f.x),mixLook(look(x,z+1),look(x+1,z+1),f.x),f.y);
    };
    for (Vertex& v : out) {
        const glm::vec2 at = glm::clamp(glm::vec2(v.pos.x, v.pos.z) / float(step), glm::vec2(0), glm::vec2(kFarQuads));
        const glm::ivec2 lo = glm::min(glm::ivec2(at), glm::ivec2(kFarQuads - 1));
        const glm::vec2 f = at - glm::vec2(lo);
        const Look l = sample(lo.x,lo.y,f);
        v.color = l.tint;
        v.uv.x = l.forest;
        v.uv.y = t.level == 0 ? l.paved :
            -l.paved * glm::smoothstep(2.0f, 12.0f, v.pos.y) * glm::smoothstep(.94f, .987f, v.normal.y);
    }
    const auto firstFeature=out.size();
    const auto* site=quarryIn(plan.island(),t);
    if (site && t.level==0) gen::addQuarry(out,*site,t.origin(),surface,3);
    gen::addLakeSurface(out, plan, t.origin(), size);
    if (!t.level) gen::addFarPools(out,plan.island(),t.origin(),size,surface);
    gen::addRiverSurface(out, plan.island().watershed(), t.origin(), size, false, &surface);
    gen::addFarRoads(out, plan, t.origin(), size, surface, t.level == 0);
    gen::addFarAirfields(out, plan, t.origin(), size, surface);
    if (t.level == 1 || t.level == 2) addMetroMasses(out, plan, t, surface);
    if (t.level >= 2) return out;
                                                                              
                                                                              
    const int blocks = int(size / town::kLayoutSize);
    const auto first = town::layoutAt(t.origin());
    std::vector<Vertex> buildings;
    for (int z = 0; z < blocks; ++z)
        for (int x = 0; x < blocks; ++x) {
            const glm::ivec2 block = first + glm::ivec2(x, z);
            const bool urban = gen::hasLayoutBuildings(plan, block);
            const auto country = !urban && t.level == 0 ? plan.layout(block) : nullptr;

            if (t.level == 1 && urban && plan.metro().tile(block)) continue;
            constexpr int side = town::kCellsPerLayoutSide;
            for (int cz = 0; cz < side; ++cz)
                for (int cx = 0; cx < side; ++cx) {
                    const grid::CellCoord cell{block.x * side + cx, block.y * side + cz};
                    const auto origin = grid::cellOrigin(cell);
                    const bool roadside = country && country->byCell.contains(grid::key(cell));
                    if (!plan.bounds().contains(cell) || (!roadside && !urban && plan.plotsIn(cell).empty() &&
                        !gen::lakeBorderCell(plan,cell) &&
                        (t.level != 0 || !plan.farmland(origin + grid::kCellSize * .5)))) continue;
                    buildings.clear();
                    const fire::Cell* damage=nullptr;
                    if (ruins) {
                        const auto it=ruins->find(grid::key(cell));
                        if (it!=ruins->end()) damage=it->second.get();
                    }
                    gen::addCellBuildings(buildings, plan, cell, gen::kLodCount - 1,
                                          urban || t.level > 0, t.level > 0, nullptr, damage);
                    const auto delta = origin - t.origin();
                    const glm::vec3 shift(float(delta.x), 0.0f, float(delta.y));
                    for (Vertex& v : buildings) v.pos += shift;
                    out.insert(out.end(), buildings.begin(), buildings.end());
                }
        }
    if (t.crowns && std::any_of(looks.begin(),looks.end(),[](const Look& s){return s.forest>.12f;})) {
        gen::treeline::Clearings clearings{float(size)};
        clearings.reserve(out,firstFeature);
        if (site) {
            const glm::vec2 mid(site->centre-t.origin());
            clearings.mark(mid-float(site->radius),mid+float(site->radius));
        }
        gen::treeline::add(out,plan.seed(),{t.x,t.z},float(size),clearings,
            [&](int x,int z,glm::vec2 f) {
                const auto l=sample(x,z,f);
                return gen::treeline::Cover{l.forest,l.paved};
            },[&](glm::vec2 p){return skylineBase(surface,p);},plan.island().jungle(),plan.island().regional(),&plan);
    }
    return out;
}

}                    
