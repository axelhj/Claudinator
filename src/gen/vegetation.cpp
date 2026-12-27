#include "gen/parking.hpp"
#include "gen/park_trees.hpp"
#include "gen/public_space.hpp"
#include "regional_style.hpp"
#include "gen/bench_surface.hpp"
#include "gen/driveways.hpp"
#include "gen/props.hpp"
#include "gen/parking_lots.hpp"
#include "gen/vegetation.hpp"
#include "gen/cell.hpp"
#include "gen/city_ground.hpp"
#include "gen/field_mesh.hpp"
#include "gen/forest.hpp"
#include "gen/grass.hpp"
#include "gen/square.hpp"
#include "rng.hpp"
#include <algorithm>
#include <array>
#include <cmath>
namespace gen {
namespace {
constexpr float kPi = 3.14159265f;
struct Ctx {
    const town::Plan& plan;
    grid::CellCoord cell;
    glm::dvec2 origin;
    std::vector<Plant> out;
    std::vector<const town::Road*> roads;                        
    std::vector<Placement> buildings;                              
    bool bushes = true;
    std::vector<town::Plot> squares;
    bool onSquare(glm::dvec2 p, double margin) const {
        for (const auto& s : squares) {
            const glm::dvec2 d = p - s.centre, h = s.size * 0.5 + margin;
            if (std::abs(glm::dot(d, s.right())) < h.x && std::abs(glm::dot(d, s.front)) < h.y) return true;
        }
        return false;
    }
    bool owns(glm::dvec2 p) const { return grid::cellAt(p.x, p.y) == cell; }
    void bench(glm::dvec2 p, glm::dvec2 dir, double base) {
        out.push_back({Model::Bench, {float(p.x - origin.x), float(base), float(p.y - origin.y)},
                       float(std::atan2(dir.x, dir.y)), 1.0f, glm::vec3(1.0f)});
    }
    bool clearOfTrees(glm::dvec2 p, double room) const {
        const glm::vec2 q(p - origin);
        for (const Plant& t : out)
            if (int(t.model) < kFirstBush && glm::length(glm::vec2(t.pos.x, t.pos.z) - q) < room) return false;
        return true;
    }
    void put(Model m, glm::dvec2 p, Rng& r, float scale = 1.0f) {
        const float g = float(plan.island().ground(p));
        const float tone = r.uniform(0.9f, 1.1f);
        out.push_back({m, {float(p.x - origin.x), g, float(p.y - origin.y)},
                       r.uniform(0.0f, 2.0f * kPi), scale * r.uniform(0.7f, 1.15f),
                       glm::vec3(tone * r.uniform(0.95f, 1.05f), tone, tone * r.uniform(0.9f, 1.05f))});
    }
    bool clear(glm::dvec2 p, double margin, float room = 0.8f, const town::Road* except = nullptr) const {
        for (const town::Road* road : roads)
            for (std::size_t k = 1; k < road->pts.size() && road != except; ++k)
                if (town::segmentDistance(p, road->pts[k - 1], road->pts[k]) < road->halfCorridor() + margin)
                    return false;
        const glm::vec2 q(p - origin);
        for (const Placement& b : buildings) {
            if (b.walk.covers(q-b.centre,std::max(.82f,float(margin)*.85f)) || b.drive.covers(q-b.centre,std::max(.82f,float(margin)*.85f))) return false;
            const glm::vec2 d = q - b.centre, right(b.forward.y, -b.forward.x);
            const glm::vec2 l(glm::dot(d, right), glm::dot(d, b.forward));
            if (b.patio.present() && b.patio.distance(l)<room+1.15f) return false;
            if (glm::all(glm::greaterThan(l, b.footprint.min - room)) &&
                glm::all(glm::lessThan(l, b.footprint.max + room)))
                return false;
        }
        return true;
    }
};
Model gardenBush(Rng& r, float palmetto) {
    const float u = r.uniform();
    if (u < palmetto) return r.chance(0.5f) ? Model::PalmettoA : Model::PalmettoB;
    if (u < palmetto + 0.3f) return r.chance(0.5f) ? Model::AzaleaA : Model::AzaleaB;
    return Model(int(Model::BushA) + int(r.below(3)));
}

Model townTree(Rng& r, double shore, bool garden) {
    const float u = r.uniform();
    if (shore < 300.0) {
        return u < 0.45f ? Model(int(Model::PalmA) + int(r.below(3)))
               : u < 0.48f ? Model(int(Model::LiveOakA) + int(r.below(2)))
                           : Model(int(Model::BroadleafA) + int(r.below(3)));
    }
    if (garden && u < 0.1f) return Model(int(Model::PineA) + int(r.below(3)));
    return u < 0.96f ? Model(int(Model::BroadleafA) + int(r.below(3)))
                     : Model(int(Model::LiveOakA) + int(r.below(2)));
}

void streetTrees(Ctx& c, const town::RoadView& view, int lod) {
    std::optional<roadparts::Near> near;
    const town::Plan& plan = c.plan;
    for (const auto& [road, ri] : view.roads) {
        const bool ring = road->kind == town::RoadKind::Ring;
        if (road->hood < 0 && !ring) continue;                                          
        const bool base = ri < plan.roads().roads.size();
        const grid::Zone zone = ring ? grid::Zone::Downtown : base ? plan.hoods()[std::size_t(road->hood)].zone
                                                                    : plan.zoneAt(road->pts.front());
        if (zone == grid::Zone::Industrial) continue;
        const bool pits = !ring && road->sidewalk >= 2.5;
        const auto district = grid::cellAt(road->pts.front().x,road->pts.front().y);
        Rng avenue(rng::hash(plan.seed(),0xA7E,district.x,district.z));
        const float density = avenue.uniform(.43f,1.76f);
        const double pitch = (pits ? 11.0 : ring ? 16.0 : 17.0) / std::sqrt(density);
        constexpr std::array species{Model::LiveOakA,Model::PineA,Model::BroadleafC,
                                                  Model::BroadleafA,Model::PineC,Model::LiveOakB};
        const Model lead = avenue.pick(species);
        const double off = pits ? road->width * 0.5 + 1.0
                         : ring ? road->halfCorridor() + 1.0
                                : road->halfCorridor() + 2.4;                      
        for (std::size_t k = 1; k < road->pts.size(); ++k) {
            const glm::dvec2 a = road->pts[k - 1], b = road->pts[k];
            const double len = glm::length(b - a);
            const glm::dvec2 dir = (b - a) / len, side(-dir.y, dir.x);
            for (int step = 0; (step + 0.5) * pitch < len; ++step) {
                const glm::dvec2 mid = a + dir * ((step + 0.5) * pitch);
                if (glm::length(mid - (c.origin + grid::kCellSize * 0.5)) > grid::kCellSize) continue;
                for (const double s : {-1.0, 1.0}) {
                    Rng r(rng::hash(plan.seed(), 0x57EE7, int(ri), int(k), step, int(s)));
                    const double jitter = pits ? 0.0 : double(r.uniform(-3.0f, 3.0f));
                    const glm::dvec2 p = mid + side * (s * off) + dir * jitter;
                    if (!c.owns(p) || !r.chance(density * (pits ? .85f : ring ? .55f : .62f))) continue;
                    if (ring && plan.region(p).hood < 0) continue;
                    if (glm::length(p - grid::kTownCentre) < town::kPlazaClear) continue;
                    if (!c.clear(p, 7.0, 2.0f, road) || plan.island().ground(p) < kMinPadGround || c.onSquare(p, 2.0)) continue;
                    Model m = r.chance(.55f) ? lead : townTree(r, plan.island().shore(p), false);
                    if ((zone == grid::Zone::Office || (pits && town::mediterraneanSun(plan,p)>.5f)) && r.chance(0.5f)) m = Model(int(Model::PalmA) + int(r.below(3)));
                    const bool oak = m == Model::LiveOakA || m == Model::LiveOakB;
                    const bool mature = rng::hash(plan.seed(), ri, k, step, int(s), 0xBA7) % 8 == 0;
                    if (mature) m = pits ? Model::GrandPine : Model::GrandHardwood;
                    c.put(m, p, r, pits ? (oak ? .78f : 1.03f) : (oak ? 1.1f : 1.36f));
                    if (mature) c.out.back().scale = matureScale(m, 27.f + float(step % 7));
                }
                if (!pits || road->sidewalk < 3.0 || !c.bushes || step % 3 != 1) continue;
                for (const double s : {-1.0, 1.0}) {
                    Rng r(rng::hash(plan.seed(), 0xBE4C, int(ri), int(k), step, int(s)));
                    const glm::dvec2 p = mid + dir * (pitch * 0.5) + side * (s * (road->width * 0.5 + 0.55));
                    if (!r.chance(0.6f) || !c.owns(p) || glm::length(p - grid::kTownCentre) < town::kPlazaClear) continue;
                    if (!c.clear(p, 7.0, 1.5f, road) || c.onSquare(p, 2.0)) continue;
                    if (!near) {
                        near.emplace(roadparts::Near{c.roads, &plan.roads(), {}});
                        near->collectBulbs();
                    }
                    if (const auto y = benchSurface(plan.island(),*near,*road,k-1,s,p,lod))
                        c.bench(p, side*s, *y);
                }
            }
        }
    }
}

void park(Ctx& c, const town::Plot& plot) {
    const glm::dvec2 h = plot.size * 0.5 - 3.5, right = plot.right();
    const double shore = c.plan.island().shore(plot.centre);
    Rng t(rng::hash(plot.seed, 0x9A4D));
    for (double y = -h.y; y <= h.y; y += 10.0)
        for (double x = -h.x; x <= h.x; x += 10.0) {
            const glm::dvec2 p = plot.centre + right * (x + t.uniform(-2.5f, 2.5f)) + plot.front * (y + t.uniform(-2.5f, 2.5f));
            if (t.chance(0.7f) && c.owns(p)) c.put(townTree(t, shore, false), p, t, 0.95f);
        }
    if (!c.bushes) return;
    Rng b(rng::hash(plot.seed, 0x9A4B));
    for (const glm::dvec2 n : {plot.front, -plot.front, right, -right}) {
        const double reach = std::abs(glm::dot(n, plot.front)) > 0.5 ? h.y + 1.5 : h.x + 1.5;
        const glm::dvec2 along(-n.y, n.x);
        const glm::dvec2 p = plot.centre + n * reach + along * (b.chance(0.5f) ? 3.5 : -3.5);
        if (b.chance(0.8f) && c.owns(p) && c.clearOfTrees(p, 1.6)) c.bench(p, -n, c.plan.island().ground(p));
    }
    Rng r(rng::hash(plot.seed, 0x9A4E));
    for (int k = r.range(6, 12); k > 0; --k) {
        const glm::dvec2 at = plot.centre + right * double(r.uniform(-1.0f, 1.0f) * float(h.x + 1.5)) +
                              plot.front * double(r.uniform(-1.0f, 1.0f) * float(h.y + 1.5));
        const Model m = gardenBush(r, 0.1f);
        for (int b = r.range(2, 5); b > 0; --b) {
            const glm::dvec2 p = at + glm::dvec2(r.uniform(-1.5f, 1.5f), r.uniform(-1.5f, 1.5f));
            if (c.owns(p)) c.put(m, p, r);
        }
    }
}

void squareTrees(Ctx& c, const town::Plot& plot) {
    const SquareLayout l = squareLayout(plot);
    Rng t(rng::hash(plot.seed, 0x5A7E));
    const Model m = townTree(t, c.plan.island().shore(plot.centre), false);
    for (const double y : l.treeY)
        for (const double s : {-1.0, 1.0}) {
            const glm::dvec2 p = onPlot(plot, {s * l.rowX, y});
            if (c.clear(p, 1.0, 1.5f)) c.put(m, p, t, m == Model::LiveOakA || m == Model::LiveOakB ? 0.65f : 0.8f);
        }
}

void gardens(Ctx& c) {
    const town::Plan& plan = c.plan;
    const auto plots = plan.plotsAt(c.cell);
    for (const auto& ref : plots.plots) {
        const auto& plot = *ref.plot;
        if (plot.site!=town::PublicSite::None) {
            plantPublicSpace(c,plot);
            continue;
        }
        if (isPark(plot)) park(c, plot);
        if (plot.square) {
            squareTrees(c, plot);
            continue;
        }
        if (plot.zone != grid::Zone::Residential && plot.zone != grid::Zone::Office) continue;
        Rng r(rng::hash(plot.seed, 0xB054));
        const glm::dvec2 h = plot.size * 0.5, right = plot.right();
        const auto at = [&](double x, double y) { return plot.centre + right * x + plot.front * y; };
        const float coast = float(plan.island().shore(plot.centre));
        const float palmetto = std::clamp(0.35f - coast / 2000.0f, 0.0f, 0.3f);
        if (plot.zone == grid::Zone::Office) {
            if (!c.bushes || !r.chance(0.6f)) continue;
            const Model m = Model(int(Model::BushA) + int(r.below(3)));
            for (double x = -h.x + 1.5; x < h.x - 1.5; x += r.uniform(1.6f, 2.4f))
                if (std::abs(x) > 3.0 && c.clear(at(x, h.y - 1.2), 0.6)) c.put(m, at(x, h.y - 1.2), r);
            continue;
        }
        Rng t(rng::hash(plot.seed, 0x7EE));
        const bool wooded = ref.index >= 0 && plot.hood >= 0 && plan.hoods()[std::size_t(plot.hood)].village;
        const int count = wooded ? t.range(3, 6) : t.range(1, 4);
        for (int k = 0; k < count; ++k) {
            const double x = t.uniform(float(1.6 - h.x), float(h.x - 1.6));
            const double y = k < 2 ? 1.7 - h.y : t.uniform(float(1.5 - h.y), 1.0f);
            const auto p = at(x, y);
            if (!c.clear(p, 1.6, 2.2f) || !c.clearOfTrees(p, 3.1)) continue;
            const auto tree = townTree(t, coast, true);
            c.put(tree, p, t, k == 0 ? (wooded ? 1.65f : 1.33f) : .93f);
        }
        if (plot.size.x>=84. && plot.size.y>=64.) {
            for (const Placement& b : c.buildings) {
                if (b.plot!=ref.index || b.type!=BuildingType::Villa || b.walk.width<=0) continue;
                const auto& path = b.walk;
                const float length = path.gate.y-path.start.y;
                for (float side : {-1.f,1.f}) {
                    for (float d=3.f; d<length-1.f; d+=.86f) {
                        const auto q = b.centre+path.at(d/length)+side*2.15f*path.right();
                        const auto p = c.origin+glm::dvec2(q);
                        if (c.bushes && c.clear(p,.5)) c.put(Model::BushB,p,t,.86f);
                    }
                    for (float x : {8.f,18.f}) {
                        const auto p = c.origin+glm::dvec2(b.centre+path.at(.65f)+side*x*path.right());
                        if (c.clear(p,1.8,2.4f) && c.clearOfTrees(p,4.)) c.put(Model::BroadleafC,p,t,.67f);
                    }
                }
            }
        }
        if (!c.bushes) continue;
        for (const Placement& b : c.buildings) {
            if (b.plot != ref.index || (b.type != BuildingType::Victorian && b.type != BuildingType::Villa)) continue;
            const Model m = gardenBush(r, palmetto * 0.5f);
            const glm::vec2 bright(b.forward.y, -b.forward.x);
            for (float x = b.footprint.min.x + 0.6f; x < b.footprint.max.x - 0.4f;
                 x += r.uniform(1.2f, 2.2f)) {
                if (std::abs(x - b.footprint.centre().x) < 1.3f || r.chance(0.25f)) continue;             
                const glm::vec2 q = b.centre + bright * x + b.forward * (b.footprint.max.y + 0.9f);
                const glm::dvec2 p = c.origin + glm::dvec2(q);
                if (c.clear(p, 0.5)) c.put(r.chance(0.75f) ? m : gardenBush(r, palmetto), p, r, 0.85f);
            }
        }
        const bool row = r.chance(.5f);
        const Model rowModel = Model(int(Model::BushA) + int(r.below(3)));
        for (double x = -h.x + 0.8; x < h.x - 0.8; x += row ? .87 : r.uniform(1.15f, 3.8f)) {
            if (std::abs(x) < 1.6 || (!row && !r.chance(0.68f))) continue;
            const glm::dvec2 p = at(x, h.y - 0.9);
            if (c.clear(p, 0.5)) c.put(row ? rowModel : gardenBush(r, palmetto), p, r, row ? 1.13f : .82f);
        }
        for (const double s : {-1.0, 1.0})
            for (double y = h.y - 5.0; y > -h.y + 1.0; y -= r.uniform(2.0f, 5.0f)) {
                if (!r.chance(0.54f)) continue;
                const glm::dvec2 p = at(s * (h.x - 0.9), y);
                if (c.clear(p, 0.5)) c.put(gardenBush(r, palmetto), p, r);
            }
    }
}

void verges(Ctx& c) {
    const town::Plan& plan = c.plan;
    for (std::size_t ri = 0; ri < plan.roads().roads.size(); ++ri) {
        const town::Road& road = plan.roads().roads[ri];
        const auto centre=c.origin+grid::kCellSize*.5;
        if (road.hood >= 0 || !plan.roads().near(ri,centre,grid::kCellSize)) continue;
        for (std::size_t k = 1; k < road.pts.size(); ++k) {
            const glm::dvec2 a = road.pts[k - 1], b = road.pts[k];
            const double len = glm::length(b - a);
            if (len<=1.e-6 || town::segmentDistance(centre,a,b)>grid::kCellSize+3.) continue;
            const glm::dvec2 dir = (b - a) / len, side(-dir.y, dir.x);
            const double along=glm::dot(centre-a,dir);
            const int start=std::max(0,int(std::floor((along-grid::kCellSize-2.5)/5.)));
            for (int step=start; step*5.0<std::min(len,along+grid::kCellSize); ++step) {
                const glm::dvec2 mid = a + dir * (step * 5.0 + 2.5);
                if (glm::length(mid - (c.origin + grid::kCellSize * 0.5)) > grid::kCellSize) continue;
                for (const double s : {-1.0, 1.0}) {
                    Rng r(rng::hash(plan.seed(), 0x7E46E, int(ri), int(k), step, int(s)));
                    Rng clump(rng::hash(plan.seed(), 0xC1, int(ri), int(k), step / 6, int(s)));
                    const town::Region reg = plan.region(mid);
                    const bool town = reg.hood >= 0;
                    if (!clump.chance(town ? 0.54f : 0.65f) || !r.chance(town ? 0.35f : 0.6f)) continue;
                    const double off = town ? road.halfCorridor() + 1.0
                                            : road.width * 0.5 + r.uniform(0.8f, 2.4f);
                    const glm::dvec2 p = mid + side * (s * off) + dir * double(r.uniform(-2.0f, 2.0f));
                    if (!c.owns(p) || plan.island().ground(p) < kMinPadGround) continue;
                    if (!c.clear(p, 0.5)) continue;
                    const float u = r.uniform();
                    const Model m = u < 0.15f ? Model::PalmettoA : Model(int(Model::BushA) + int(r.below(3)));
                    c.put(m, p, r, town ? 0.63f : 0.94f);
                }
            }
        }
    }
}

std::vector<Placement> buildingsAround(const town::Plan& plan, grid::CellCoord cell) {
    std::vector<Placement> out;
    const glm::dvec2 origin = grid::cellOrigin(cell);
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx) {
            const grid::CellCoord n{cell.x + dx, cell.z + dz};
            const glm::vec2 shift(grid::cellOrigin(n) - origin);
            for (Placement p : planCell(plan, n)) {
                p.centre += shift;
                out.push_back(p);
            }
        }
    return out;
}

float roomAt(glm::vec2 q, const std::vector<Placement>& buildings) {
    float room = 1e9f;
    for (const Placement& b : buildings) {
        const glm::vec2 d = q - b.centre, right(b.forward.y, -b.forward.x);
        const glm::vec2 l(glm::dot(d, right), glm::dot(d, b.forward));
        const glm::vec2 out = glm::max(glm::max(b.footprint.min - l, l - b.footprint.max), glm::vec2(0.0f));
        room = std::min(room, glm::length(out));
        if (b.patio.present()) room=std::min(room,b.patio.distance(l));
    }
    return room;
}

void pruneTrees(std::vector<Plant>& plants, const std::vector<Placement>& buildings) {
    std::erase_if(plants, [&](Plant& t) {
        const float reach = crownReach(t.model) * t.scale;
        if (reach <= 0.0f) return false;
        const float room = roomAt({t.pos.x, t.pos.z}, buildings);
        if (reach + kCrownGap <= room) return false;
        t.scale *= std::max(room - kCrownGap, 0.0f) / reach;
        return t.scale < kMinTreeScale;
    });
}

}              

Instances plantCell(const town::Plan& plan, grid::CellCoord cell, int lod) {
    if (lod >= kPlantLods) return {};
    Ctx c{plan, cell, grid::cellOrigin(cell), {}, {}, {}, true, {}};
    const auto roads = plan.roadsNear(cell, 40.0);
    for (const auto& ref : roads.roads) c.roads.push_back(ref.road);
    addForest(c.out, plan, cell, lod);
    c.buildings = planCell(plan, cell);
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx)
            for (const std::uint32_t i : plan.plotsIn({cell.x + dx, cell.z + dz}))
                if (plan.plots()[i].square) c.squares.push_back(plan.plots()[i]);
    c.bushes = lod < 2;                               
    parkTrees(c);
    avenueGroves(c);
    gardens(c);
    streetTrees(c, roads, lod);
    const auto nearby=buildingsAround(plan,cell);
    pruneTrees(c.out,nearby);
    lotTrees(c.out, plan, cell);
    if (lod < 2) {                                 
        std::vector<Plant> cars = parkCars(plan, cell, c.buildings);
        dropCarsInTrees(cars, c.out);
        c.out.insert(c.out.end(), cars.begin(), cars.end());
    }
    if (c.bushes) {
        verges(c);
        placeProps(c.out,plan,cell,c.buildings,c.roads);
    }
    if (const auto* park = plan.metroPark(town::layoutAt(c.origin + grid::kCellSize * .5))) {
        std::erase_if(c.out, [&](const Plant& t) {
            return t.model <= Model::PalmettoB && onTrail(park, c.origin + glm::dvec2(t.pos.x, t.pos.z), 2.45);
        });
    }
    Driveways(plan,cell,nearby).clear(c.out);
    if (lod == 0) {
        addGrass(c.out, plan, cell, c.roads, c.buildings);
    }
    if (lod < 2) addCropPlants(c.out, plan, cell, c.roads);
    return packPlants(std::move(c.out));
}

}                  
