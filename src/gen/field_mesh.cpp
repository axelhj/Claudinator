#include "gen/stop_clearance.hpp"
#include "gen/field_mesh.hpp"
#include "gen/front_walk.hpp"
#include "gen/track_approach.hpp"
#include "rural_surface.hpp"
#include "gen/far_terrain.hpp"
#include <glm/gtc/packing.hpp>

#include "gen/terrain_drape.hpp"
#include "gen/terrain_mesh.hpp"
#include "noise.hpp"
#include "rng.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <optional>

namespace gen {
namespace {

using drape::P2;
using drape::clip;
using drape::cross;

                                              
struct TerrainGrid {
    int n;
    double step;
    std::vector<double> h;                                        

    TerrainGrid(const terrain::Island& island, P2 origin, int lod)
        : n(terrainQuads(lod)), step(grid::kCellSize / n), h(std::size_t((n + 3) * (n + 3))) {
        for (int j = 0; j < n + 3; ++j)
            for (int i = 0; i < n + 3; ++i)
                h[std::size_t(j * (n + 3) + i)] = island.ground(origin + P2(i - 1, j - 1) * step);
    }
    double H(int i, int j) const { return h[std::size_t((j + 1) * (n + 3) + (i + 1))]; }
                                                                                 
    double at(P2 p) const {
        const int i = std::clamp(int(std::floor(p.x / step)), 0, n - 1), j = std::clamp(int(std::floor(p.y / step)), 0, n - 1);
        const double fx = p.x / step - i, fy = p.y / step - j;
        const double a = H(i, j), b = H(i + 1, j), c = H(i + 1, j + 1), d = H(i, j + 1);
        return fx + fy <= 1.0 ? a + (b - a) * fx + (d - a) * fy : c + (d - c) * (1.0 - fx) + (b - c) * (1.0 - fy);
    }
};

double segmentGap(P2 a, P2 b, P2 c, P2 d) {                                 
    if (town::segmentCross(a, b, c, d)) return 0.0;
    return std::min({town::segmentDistance(a, c, d), town::segmentDistance(b, c, d),
                     town::segmentDistance(c, a, b), town::segmentDistance(d, a, b)});
}

                                                            
bool nearTrack(const town::Plan& plan, const std::vector<P2>& poly, double gap) {
    P2 pl(1e9), ph(-1e9);
    for (const P2 p : poly) pl = glm::min(pl, p), ph = glm::max(ph, p);
    for (const town::Track& t : plan.tracksIn(pl-gap,ph+gap)) {
        if (t.hi.x < pl.x - gap || t.lo.x > ph.x + gap || t.hi.y < pl.y - gap || t.lo.y > ph.y + gap) continue;
        for (std::size_t k = 1; k < t.pts.size(); ++k) {
            const P2 a = t.pts[k - 1], b = t.pts[k];
            if (town::insideParcel(poly,a)) return true;
            for (std::size_t e = 0; e < poly.size(); ++e)
                if (segmentGap(a, b, poly[e], poly[(e + 1) % poly.size()]) < gap) return true;
        }
    }
    return false;
}

}              

void forEachField(const town::Plan& plan, grid::CellCoord cell, const std::function<void(const CropField&)>& fn) {
    if (plan.island().desert()) return;
    const P2 o = grid::cellOrigin(cell), mx = o + grid::kCellSize;


    constexpr double gap=town::kArterialWidth*.5+3.;
    double margin=0.;
    std::vector<std::pair<P2,P2>> highways;
    std::vector<town::Plot> homes;
    std::vector<const town::RoadStop*> stops;
    const auto gather=[&](double reach) {
        if (reach<=margin) return;
        margin=std::max(400.,reach*1.5);
        stops=activeStops(plan,cell,margin);
        highways.clear();
        const auto local = plan.countryRoads(o - margin, mx + margin);
        homes.clear();
        if (!local.roads.empty()) {
            const auto first = town::layoutAt(o - margin - 60.0), last = town::layoutAt(mx + margin + 60.0);
            for (int z = first.y; z <= last.y; ++z)
                for (int x = first.x; x <= last.x; ++x) {
                    if (plan.metro().tile({x, z}) || town::settlementDistrict(plan, {x, z}) != town::District::Rural) continue;
                    if (const auto tile = plan.layout({x, z}))
                        homes.insert(homes.end(), tile->plots.begin(), tile->plots.end());
                }
        }
        for (const auto& ref : local.roads) {
            const auto& points = ref.road->pts;
            for (std::size_t k = 1; k < points.size(); ++k) {
                if (glm::any(glm::greaterThan(glm::min(points[k - 1], points[k]), mx + margin)) ||
                    glm::any(glm::lessThan(glm::max(points[k - 1], points[k]), o - margin))) continue;
                highways.emplace_back(points[k - 1], points[k]);
            }
        }
        const auto& net=plan.roads();
        for (std::size_t ri=0;ri<net.roads.size();++ri) {
            const auto& road=net.roads[ri];
            if (road.hood>=0 || !net.near(ri,(o+mx)*.5,margin+.5*grid::kCellSize)) continue;
            for (std::size_t k=1;k<road.pts.size();++k) {
                const auto a=road.pts[k-1],b=road.pts[k];
                if (glm::any(glm::greaterThan(glm::min(a,b),mx+margin)) ||
                    glm::any(glm::lessThan(glm::max(a,b),o-margin))) continue;
                highways.emplace_back(a,b);
            }
        }
    };
    const int i0 = int(std::floor(o.x / town::kFarmPitch)) - 1, i1 = int(std::floor(mx.x / town::kFarmPitch)) + 1;
    const int j0 = int(std::floor(o.y / town::kFarmPitch)) - 1, j1 = int(std::floor(mx.y / town::kFarmPitch)) + 1;
    for (int fj = j0; fj <= j1; ++fj)
        for (int fi = i0; fi <= i1; ++fi) {
            const town::Farm f = town::farm(plan.island(), fi, fj);
            P2 lo(1e9), hi(-1e9);
            for (int k = 0; k < 4; ++k) {
                const P2 l = f.local(o + P2(k & 1, k >> 1) * grid::kCellSize);
                lo = glm::min(lo, l), hi = glm::max(hi, l);
            }
            for (int b = int(std::floor(lo.y-.9)); b <= int(std::floor(hi.y+.9)); ++b)
                for (int a = int(std::floor(lo.x - .9)); a <= int(std::floor(hi.x + .9)); ++a) {
                    const town::Crop crop = town::cropOf(f, {a, b});
                    if (crop == town::Crop::Pasture) continue;
                    const auto site = f.nucleus({a,b});
                    const auto centre = f.pos(site.x,site.y);
                    if (glm::distance(centre,glm::clamp(centre,o,mx)) > 1.2*std::max(f.field.x,f.field.y) ||
                        glm::distance(centre,f.site)>700.) continue;
                    auto poly = f.parcel({a, b});
                    P2 pl(1e9), ph(-1e9);
                    for (const P2 p : poly) pl = glm::min(pl, p), ph = glm::max(ph, p);
                    if (ph.x <= o.x || pl.x >= mx.x || ph.y <= o.y || pl.y >= mx.y) continue;
                                                                                        
                    if (!plan.farmland(centre) || plan.island().quarryReserved(centre,.5*glm::length(ph-pl)+3.)) continue;
                    // A small pond can fit between the parcel's radial
                    // suitability probes. Keep planted rows off the bank.
                    const auto& ponds=plan.island().ponds();
                    const auto nearby=ponds.near(centre);
                    if (std::any_of(nearby.begin(),nearby.end(),[&](unsigned index) {
                        const auto& pond=ponds.all()[index];
                        return glm::distance(pond.centre,glm::clamp(pond.centre,pl,ph))<pond.reach();
                    })) continue;
                    gather(glm::length(ph - pl) + 60.0);
                    if(std::any_of(stops.begin(),stops.end(),[&](const auto* stop){
                        return glm::distance(stop->centre,glm::clamp(stop->centre,pl,ph))<55.;
                    })) continue;
                    // Even inside the farm belt, leave the sandy foreshore
                    // clear all the way to the raised pedestrian deck.
                    const bool beach=plan.frame().streaming && plan.island().shore(centre)<600.;
                    const auto suitable = [&](P2 q) {
                        if (beach && plan.island().shore(q)<205.) return false;
                        for (const auto& [x,y] : highways)
                            if (town::segmentDistance(q,x,y)<=gap) return false;
                        for (const auto& plot : homes) {
                            const auto delta = q - plot.centre;
                            if (std::abs(glm::dot(delta, plot.right())) < plot.size.x * 0.5 + 6.0 &&
                                std::abs(glm::dot(delta, plot.front)) < plot.size.y * 0.5 + 6.0) return false;
                        }

                        return town::farmAt(plan.island().seed(),q)==f && plan.farmland(q);
                    };
                    if (!suitable(centre)) continue;



                    double area = 0.;
                    for (auto& end : poly) {
                        const int steps = std::max(1,int(std::ceil(glm::distance(centre,end)/18.)));
                        for (int j=1; j<=steps; ++j) {
                            if (suitable(glm::mix(centre,end,double(j)/steps))) continue;
                            end = glm::mix(centre,end,(j-.87)/steps);
                            break;
                        }
                    }
                    for (std::size_t j=0; j<poly.size(); ++j)
                        area += cross(poly[j]-centre,poly[(j+1)%poly.size()]-centre);
                    if (area<640. || nearTrack(plan,poly,town::kTrackHalf+.3)) continue;
                    Rng r(rng::hash(f.seed, a, b, 7));
                    const P2 along = f.contour || r.chance(0.5f) ? f.u : f.v;
                    fn(CropField{std::move(poly), along, P2(-along.y, along.x), f.site, crop, rng::hash(f.seed, a, b, 9), f.stone, centre});
                }
        }
}

void markFieldBackdrop(std::vector<Vertex>& ground, const town::Plan& plan, grid::CellCoord cell) {
    if (plan.island().desert()) return;

    constexpr double pitch = world::kFarTile[0] / world::kFarQuads;
    constexpr int quads = int(grid::kCellSize / pitch), side = quads + 1;
    const auto origin = grid::cellOrigin(cell);
    std::array<glm::vec3, side * side> tint;
    bool farmland = false;
    for (int z = 0; z < side; ++z)
        for (int x = 0; x < side; ++x) {
            const auto crop = world::farCropTint(plan, origin + glm::dvec2(x, z) * pitch);
            farmland |= crop.has_value();
            tint[std::size_t(z * side + x)] = crop.value_or(glm::vec3(1));
        }
    if (!farmland) return;

    for (auto& vertex : ground) {
        if (vertex.material != std::uint32_t(Material::Ground)) continue;
        const glm::vec2 sample = glm::clamp(glm::vec2(vertex.pos.x, vertex.pos.z) / float(pitch),
                                           glm::vec2(0), glm::vec2(quads));
        const auto lo = glm::min(glm::ivec2(sample), glm::ivec2(quads - 1));
        const auto f = sample - glm::vec2(lo);
        const auto at = [&](int dx, int dz) { return tint[std::size_t((lo.y + dz) * side + lo.x + dx)]; };
        const auto colour = glm::mix(glm::mix(at(0, 0), at(1, 0), f.x), glm::mix(at(0, 1), at(1, 1), f.x), f.y);
        if (colour != glm::vec3(1)) vertex.windowId = glm::packUnorm4x8(glm::vec4(colour * .25f, 1.0f));
    }
}

void addFields(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod,
               const TerrainSurface& surface) {
    const P2 o = grid::cellOrigin(cell);


    const double lift = lod == 0 ? 0.025 : 0.04;
    forEachField(plan, cell, [&](const CropField& fl) {
        const glm::vec3 tint = town::cropColour(fl.crop) * 1.08f;
        std::vector<P2> local;
        for (const P2 p : fl.poly) local.push_back(p - o);


        for (std::size_t i=0; i<local.size(); ++i)
            drape::polygon(out, surface, {fl.centre-o,local[i],local[(i+1)%local.size()]}, lift, [&](P2 p, double y, glm::vec3 n) {
            const P2 w = p + o - fl.site;
            return Vertex{{float(p.x), float(y), float(p.y)}, n, {float(glm::dot(w, fl.across)), float(glm::dot(w, fl.along))},
                          tint, std::uint32_t(Material::Crop), 0};
        });
    });
}

void addCropPlants(std::vector<Plant>& out, const town::Plan& plan, grid::CellCoord cell,
                   const std::vector<const town::Road*>& roads, std::vector<CropField>* planted) {
    const P2 o = grid::cellOrigin(cell);
    std::optional<TerrainGrid> tg;
    forEachField(plan, cell, [&](const CropField& fl) {
        if (planted) planted->push_back(fl);
        if (fl.crop == town::Crop::Ploughed || fl.crop == town::Crop::Pasture) return;
        if (!tg) tg.emplace(plan.island(), o, 0);
        const bool greens = fl.crop == town::Crop::Greens;
                                                                                                      
        const double rowStep = greens ? kCropRow : 2.0 * kCropRow, step = greens ? 0.55 : 1.0;
        P2 lo(1e9), hi(-1e9);
        for (const P2 p : fl.poly) {
            const P2 w = p - fl.site, l(glm::dot(w, fl.across), glm::dot(w, fl.along));
            lo = glm::min(lo, l), hi = glm::max(hi, l);
        }
                                                                                                 
        struct Seg {
            P2 a, b;
            double clear;
        };
        std::vector<Seg> segs;
        P2 pl(1e9), ph(-1e9);
        for (const P2 p : fl.poly) pl = glm::min(pl, p), ph = glm::max(ph, p);
        for (const town::Road* road : roads)
            for (std::size_t k = 1; k < road->pts.size(); ++k) {
                const P2 a = road->pts[k - 1], b = road->pts[k];
                const double c = road->halfCorridor() + 3.0;                                     
                if (std::max(a.x, b.x) + c < pl.x || std::min(a.x, b.x) - c > ph.x || std::max(a.y, b.y) + c < pl.y ||
                    std::min(a.y, b.y) - c > ph.y)
                    continue;
                segs.push_back({a, b, c});
            }
        const float yaw = std::atan2(-float(fl.along.y), float(fl.along.x));                                 
        const glm::vec3 tint = fl.crop == town::Crop::Wheat ? glm::vec3(2.15f, 1.19f, .42f)
                               : fl.crop == town::Crop::Hay ? glm::vec3(1.27f, 1.02f, .57f)
                                                            : glm::vec3(.77f, 1.05f, .61f);
        for (int k = int(std::ceil(lo.x / rowStep)); k * rowStep <= hi.x; ++k)
            for (int m = int(std::ceil(lo.y / step)); m * step <= hi.y; ++m) {
                Rng r(rng::hash(fl.seed, k, m));
                const P2 p = fl.site + fl.across * (k * rowStep + r.uniform(-0.04f, 0.04f)) +
                             fl.along * (m * step + r.uniform(-0.12f, 0.12f) * step);
                const P2 l = p - o;
                if (l.x < 0.0 || l.y < 0.0 || l.x >= grid::kCellSize || l.y >= grid::kCellSize) continue;
                if (!town::insideParcel(fl.poly,p) || r.chance(.04f)) continue;
                bool clear = true;
                for (const Seg& sg : segs) clear = clear && town::segmentDistance(p, sg.a, sg.b) > sg.clear;
                if (!clear) continue;
                out.push_back({greens ? Model::CropHead : Model::CropStalks, {float(l.x), float(tg->at(l)), float(l.y)},
                               yaw + (greens ? r.uniform(0.0f, 6.283f) : r.chance(0.5f) ? 3.1416f : 0.0f),
                               r.uniform(0.85f, 1.15f) * (fl.crop == town::Crop::Hay ? 0.65f : 1.0f), tint * r.uniform(0.71f, 0.87f)});
            }
    });
}

void addTracks(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod,
               const TerrainSurface& surface) {
    const P2 o = grid::cellOrigin(cell), mx = o + grid::kCellSize;
    if (plan.metro().tile(town::layoutAt(o + grid::kCellSize * .5))) return;
    yardApron(out,plan,o,surface,lod);
    const double lift = lod == 0 ? 0.05 : lod == 1 ? 0.12 : 0.32;                              
    constexpr double half = town::kTrackHalf;
    const auto normal = [](P2 d) {
        const double len = glm::length(d);
        return len > 1e-6 ? P2(-d.y, d.x) / len : P2(0.0);
    };
    for (const town::Track& t : plan.tracksIn(o-half-.5,mx+half+.5)) {
        if (glm::any(glm::lessThan(t.hi + half+.4, o)) || glm::any(glm::greaterThan(t.lo - half-.4, mx))) continue;
        const auto seed = rng::hash(plan.seed(), t.farmI, t.farmJ);
        const auto surfaceKind = seed%5;
        const bool dirt=town::dirtTrack(plan,t);
        const TrackApproach approach(plan,t.pts.back(),o);
        double length=0.;
        const glm::vec3 soil = surfaceKind == 2 ? glm::vec3(1.4f,1.48f,1.64f) :
                               surfaceKind == 3 ? glm::vec3(.64f,.58f,.52f) :
                               surfaceKind == 4 ? glm::vec3(1.25f,.91f,.76f) : glm::vec3(1);
        for (std::size_t k = 1; k < t.pts.size(); ++k) {
            const P2 a = t.pts[k - 1], b = t.pts[k], side = normal(b - a);
            const double arc=length;
            length+=glm::distance(a,b);
            if (glm::dot(side, side) < 0.5 || glm::any(glm::lessThan(glm::max(a, b) + half+.4, o)) ||
                glm::any(glm::greaterThan(glm::min(a, b) - half-.4, mx))) continue;
                                                                                                 
            const auto joined = [&](P2 next) {
                const P2 sum = side + normal(next);
                return glm::dot(sum, sum) > 1e-8 ? glm::normalize(sum) : side;
            };
            const P2 first = k > 1 ? joined(a - t.pts[k - 2]) : side;
            const P2 last = k + 1 < t.pts.size() ? joined(t.pts[k + 1] - b) : side;
            const bool ramp=approach.road && town::segmentDistance(approach.gate,a,b)<90.;
            const int steps=ramp ? int(std::ceil(glm::distance(a,b)/2.5)) :
                lod==0 ? int(std::ceil(glm::distance(a,b)/8.)) : 1;
            const auto section = [&](int j, int sign) {
                const double u = double(j) / steps;
                const P2 p = glm::mix(a, b, u), across = glm::mix(first, last, u);
                const double fade = surfaceKind < 2 ? 1. : 1.-.24*(double(k-1)+u)/double(t.pts.size()-1);
                const double flare=.32*(1.-glm::smoothstep(3.,16.,glm::distance(p,approach.gate)));
                const double outer=flare+(dirt ? fade*(town::kDirtTrackHalf-.1+.13*noise::gradient(seed,p/12.+double(sign))) : half);
                const double inner = 0.56 + 0.23 * noise::gradient(seed, p / 9.0 + P2(5.2 * sign, 7.3));
                return std::pair{p + across * (sign * outer) - o, p + across * (sign * inner) - o};
            };
            const auto draw = [&](const std::vector<P2>& band) {
                auto local=band;
                for (const auto& [e0, e1] : {std::pair{P2(0, 0), P2(0, 1)}, std::pair{P2(0, 1), P2(1, 1)},
                                             std::pair{P2(1, 1), P2(1, 0)}, std::pair{P2(1, 0), P2(0, 0)}})
                    if (local.size() >= 3) local = clip(local, e0 * grid::kCellSize, e1 * grid::kCellSize, -1.0);
                if (local.size() < 3) return;
                drape::polygon(out, surface, local, lift, [&](P2 p, double y, glm::vec3 n) {
                    const P2 w = p + o;
                    if (ramp) y=approach.height(w,y,lod);
                    const float tint=.88f+.25f*float(noise::gradient(seed,w/22.));
                    const glm::vec2 uv(glm::dot(w-a,side),arc+glm::dot(w-a,P2(side.y,-side.x)));
                    return Vertex{{float(p.x),float(y),float(p.y)},n,dirt ? glm::vec2(w) : uv,
                                  (dirt ? soil : glm::vec3(1.07f))*tint,
                                  std::uint32_t(dirt ? Material::DirtTrack : Material::Asphalt),0};
                },[&](const auto& x,const auto& y) {
                    if (ramp) driveWall(out,x,y,band,false,false);
                });
            };
            for (int j = 0; j < steps; ++j) {
                const auto [left0, leftInner0] = section(j, -1);
                const auto [left1, leftInner1] = section(j + 1, -1);
                const auto [right0, rightInner0] = section(j, 1);
                const auto [right1, rightInner1] = section(j + 1, 1);
                if (dirt && lod==0 && surfaceKind<2 && glm::distance(glm::mix(a,b,double(j+1)/steps),approach.gate)>35.) {
                    draw({left0, left1, leftInner1, leftInner0});
                    draw({rightInner0, rightInner1, right1, right0});
                } else draw({left0, left1, right1, right0});
            }
        }
    }
}

}                  
