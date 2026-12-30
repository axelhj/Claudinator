#include "gen/trails.hpp"
#include "gen/park_trees.hpp"
#include "gen/forest.hpp"
#include "gen/forest_sample.hpp"
#include "gen/desert_plants.hpp"
#include "gen/meadow.hpp"
#include "gen/scrub.hpp"
#include "gen/rainforest.hpp"
#include "gen/grass_style.hpp"

#include "gen/city_ground.hpp"
#include "gen/river_surface.hpp"
#include "noise.hpp"
#include "terrain_outer.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace gen {
namespace {

constexpr float kPi = 3.14159265f;
static_assert(int(grid::kCellSize) % int(kForestPitch) == 0);

Model pick(Rng& r, Model first, int count) { return Model(int(first) + int(r.below(std::uint32_t(count)))); }

                                                                                
Model forestTree(const town::Plan& plan, glm::dvec2 p, double height, Rng& r) {
    const terrain::Island& island = plan.island();
    if (plan.metro().district(p) != town::District::Rural || town::hoodAt(plan.island(),plan.hoods(),p).hood >= 0)
        return townTree(r, plan, p);
    if (island.jungle()) return rainforest::canopy(plan,p,height,r);
    const auto reserve = plan.metro().reserveAt(town::layoutAt(p));
    if (reserve == town::ReserveUse::Fields || (height < 130. && plan.land(p).cultivation > .32))
        return leafyTree(r);
    const float damp = riverMoisture(island.watershed(), p, height);
    const double mountain = island.sample(p).weight[std::size_t(terrain::Landscape::Mountains)];
    const float upland = glm::smoothstep(65.f, 245.f, float(height));
    const bool wild = reserve == town::ReserveUse::Woodland || mountain > .45 || height > 90.;
    const float pine = wild ? .73f + .23f * upland - .36f * damp : .13f * (1.f - damp);
    return r.chance(pine) ? pick(r, Model::PineA, 3) : leafyTree(r);
}

struct Stand {
    Model lead;
    float age;                     
};
constexpr double kStand = 104.0;

using Stands = std::unordered_map<std::uint64_t, Stand>;
Stand standAt(Stands& stands, const town::Plan& plan, glm::dvec2 p) {
    const glm::ivec2 g(glm::floor(p / kStand));
    double best = 1e18;
    glm::ivec2 pick = g;
    glm::dvec2 centre = p;
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx) {
            const glm::ivec2 q = g + glm::ivec2(dx, dz);
            Rng j(rng::hash(plan.seed(), 0x57A, q.x, q.y));
            const glm::dvec2 c = (glm::dvec2(q) + glm::dvec2(j.uniform(0.15f, 0.85f), j.uniform(0.15f, 0.85f))) * kStand;
            if (const double d = glm::length(c - p); d < best) best = d, pick = q, centre = c;
        }
    const auto key = grid::pack(pick.x, pick.y);
    if (const auto it = stands.find(key); it != stands.end()) return it->second;
    Rng r(rng::hash(plan.seed(), 0x57B, pick.x, pick.y));
    const Model lead = forestTree(plan, centre, plan.island().ground(centre), r);
    return stands.emplace(key, Stand{lead, r.uniform()}).first->second;
}

}              

glm::vec3 regionalTint(const town::Plan& plan, glm::dvec2 p) {
    if (plan.island().jungle()) return rainforest::floorTint(plan.seed(),p);
    const float climate = float(terrain::outer::province(plan.seed(),p));
    const auto wet = glm::mix(glm::vec3(1.f),glm::vec3(.69f,1.08f,1.16f),glm::smoothstep(.05f,.46f,climate));
    return glm::mix(wet,glm::vec3(1.63f,1.20f,1.12f),glm::smoothstep(.04f,.47f,-climate));
}

static ForestCover forestAt(const town::Plan& plan, glm::dvec2 p) {
    if (plan.island().desert()) return {};
    const auto district = plan.metro().district(p);
    const auto* garden = plan.metroPark(town::layoutAt(p));
    if (garden && garden->onPitch(p, 7.)) return {};
    const float park = garden ? garden->coverage(p) : 0.f;
    const bool outskirts = district == town::District::Suburb || district == town::District::Upscale ||
                           district == town::District::Industrial;
    if (park <= 0.0f && !outskirts && district != town::District::Rural) return {};
                                                                         
                                                      
    const std::uint64_t gs = rng::hash(plan.seed(), 0x6E0E);
    const double gapGrove = outskirts ? 0.88 * glm::smoothstep(-.09, .32, noise::fbm(gs, p / 165.0, 3)) : 0.0;
    if (outskirts && park <= 0.0f && gapGrove < 0.03) return {};
    const terrain::Island& island = plan.island();
    const double h = island.ground(p);
    if (h < 2.5 || plan.waterReserved(p)) return {};
    const auto river = island.watershed().sample(p);
    const double upland = uplandShore(island, p);
    const double rise = plan.lake() ? h - plan.lake()->surface : 0.;
    const double bank = std::max(upland * glm::smoothstep(1.5, 6., rise) * (1. - glm::smoothstep(23., 70., rise)),
                                 river ? double(riverMoisture(*river, h)) : 0.);
    const double treeline = 1.0 - (island.jungle() ? glm::smoothstep(850.,1150.,h) : glm::smoothstep(540.,810.,h));
    if (h >= terrain::kAlpineGrassLimit || (treeline <= 0.0 && bank <= 0.0)) return {};
    if (town::slopeAt(island, p) > 0.8) return {};
    const town::Region r = plan.region(p);
    if (r.hood == 0 && glm::length(p - grid::kTownCentre) < town::kPlazaClear + 30.0) return {};
    if (plan.onAirfield(p, 30.0) || plan.onHarbour(p, 12.0) || plan.nearRail(p, 14.0)) return {};

    if (park > 0.0f || outskirts) {
        const double woodland = park > 0.0f ? glm::smoothstep(-0.15, 0.45, noise::fbm(gs, p / 155.0, 3)) : 0.0;
        return {float(std::max(gapGrove, park * (.13 + .58 * woodland)))};
    }
    const auto meadow = r.hood < 0 ? meadowAt(island, p, upland) : Meadow{};
    const float stream = river && r.hood < 0 ? streamBank(*river) : 0.f;
    const auto natural = [&](double canopy) -> ForestCover {
        // A few isolated trees survive even in open water meadows.
        const float opening = meadow.opening * (1.f - stream);
        const float trees = float(canopy) * (1.f - .956f * opening);
        return {std::max(trees, float(.032 * meadow.shore * treeline)), opening, stream};
    };
    if ((bank > .04 || stream > 0.f) && r.hood < 0) {
        const double clump = noise::fbm(gs+11,p/86.,2) + .34*noise::gradient(gs+12,p/24.);
        const double stand = glm::smoothstep(-.24,.15,clump);
        if (stream > .05f)
            return natural(glm::mix(.88 * bank * stand, (.16 + .48 * stand) * treeline, double(stream)));
        if (bank * stand > .12) return natural(.88 * bank * stand);
    }
    const town::Land land = r.hood < 0 && !r.green ? plan.land(p) : town::Land{};
    const bool built = r.hood >= 0 && !r.green, farmed = r.hood < 0 && !r.green && land.cultivation > 0.5;
    bool pasture = false;                                                                
    if (farmed) {
        const town::Farm f = plan.farmAt(p);
        const glm::ivec2 field = f.fieldOf(p);
        pasture = field != glm::ivec2(0) && town::cropOf(f, field) == town::Crop::Pasture;
        if (!pasture) return {};
    }
                                                                                             
                                                                                         
                                                                                     
    const double g = noise::fbm(gs, p / 200.0, 3) + 0.3 * noise::fbm(gs + 1, p / 35.0, 2);
    double near = 1.0 - glm::smoothstep(0.0, kGroveReach, r.edge);
    if (built) near *= 1.0 - glm::smoothstep(0.6 * kGroveInto, kGroveInto, r.edge);
    const double grove = glm::smoothstep(0.0, 0.25, g + 0.55 * near - 0.3);
    if (built && (plan.hoods()[std::size_t(r.hood)].village || plan.hoods()[std::size_t(r.hood)].suburb))
        return {float(std::max(.88 * grove, .16 + .66 * glm::smoothstep(-.32, .21, g)))};
    if (built || (pasture && h < 60.0)) return {float(0.85 * grove)};
                                                                                           
                                                                                      
    const std::uint64_t s = rng::hash(plan.seed(), 0xF0E);
    if (island.jungle()) return natural(rainforest::cover(s,p,treeline));
    const double n = noise::fbm(s, p / 260.0, 3) + 0.35 * noise::fbm(s + 1, p / 60.0, 2);
    const double mountain = 0.35 * glm::smoothstep(40.0, 120.0, h);
    const auto reserve = plan.metro().reserveAt(town::layoutAt(p));
    const auto bend = 180.0 * noise::fbm(s + 2, p / 650.0, 2);
    const double clearings = noise::fbm(s + 3, (p + glm::dvec2(bend, -bend)) / 760.0, 3);
    const double gap = glm::smoothstep(0.16, 0.38, clearings);
    const double corridor = reserve == town::ReserveUse::Woodland || reserve == town::ReserveUse::River ? 0.20 : 0.0;
    const double rain = terrain::outer::province(plan.seed(),p);
    const double wild = std::clamp((n + 0.25 + mountain + corridor + .84 * rain) * 1.6, 0.0, 0.88) *
        (1.0 - glm::smoothstep(0.3, 0.7, land.heath)) * (1.0 - 0.86 * gap * (1.0 - bank));
    const double shoreGrove = bank * glm::smoothstep(-0.15, 0.28, n + 0.12) * 0.84;
                                                                                           
    return natural(std::max(shoreGrove, treeline * (1.-.91*glm::smoothstep(.15,.55,-rain)) *
        std::max(0.85 * grove, r.edge < town::kGreenbelt && !pasture ? 0.0 : wild)));
}

float forestDensity(const town::Plan& plan, glm::dvec2 p) {
    return forestAt(plan, p).density;
}

ForestCover canopyAt(const town::Plan& plan, glm::dvec2 p) {
    const auto district = plan.metro().district(p);
    auto cover = forestAt(plan, p);
    if (district != town::District::Rural) cover.density *= pavedDistrict(district) ? .20f : .70f;
    return cover;
}

float canopyCoverage(const town::Plan& plan, glm::dvec2 p) {
    return canopyAt(plan,p).density;
}

void tintGroundCover(std::vector<Vertex>& vertices, const town::Plan& plan, grid::CellCoord cell) {
    const glm::dvec2 origin = grid::cellOrigin(cell);
    if (plan.island().desert()) {
        for (auto& v:vertices) if (v.material==std::uint32_t(Material::Ground))
            v.color=plan.island().desertTint(origin+glm::dvec2(v.pos.x,v.pos.z));
        return;
    }
    bool heath = false;
    for (const glm::dvec2 f : {glm::dvec2(0.0), glm::dvec2(1.0, 0.0), glm::dvec2(0.0, 1.0), glm::dvec2(1.0), glm::dvec2(0.5)})
        heath = heath || plan.land(origin + f * grid::kCellSize).cultivation < 1.0;
    constexpr int quads = 8, side = quads + 1;
    constexpr double pitch = grid::kCellSize / quads;
    Stands stands;
    std::array<glm::vec3, side * side> cover;
    cover.fill(glm::vec3(-1.f));
    const auto sample = [&](int x, int z) {
        auto& c = cover[std::size_t(z * side + x)];
        if (c.x < 0.f) {
            const auto p = origin + glm::dvec2(x, z) * pitch;
            const auto site = canopyAt(plan, p);
            c.x = site.density;
            c.y = c.x > 0.f && isPineModel(standAt(stands, plan, p).lead) ? c.x * (1.f - site.stream) : 0.f;
            c.z = site.opening;
        }
        return c;
    };
    const auto climate = regionalTint(plan,origin+grid::kCellSize*.5);
    struct Cover { float heath; glm::vec3 litter; };
    std::unordered_map<std::uint64_t, Cover> seen;
    const auto* park = plan.metroPark(town::layoutAt(origin + grid::kCellSize * .5));
    for (Vertex& v : vertices) {
        if (v.material != std::uint32_t(Material::Ground)) continue;
        const glm::dvec2 local(v.pos.x, v.pos.z), p = origin + local;
        if (heath) {
            const std::uint64_t key = grid::pack(int(std::lround(p.x * 2.0)), int(std::lround(p.y * 2.0)));
            auto it = seen.find(key);
            if (it == seen.end()) {
                Cover data{float(plan.land(p).heath), glm::vec3(1.f)};
                if (v.uv.y <= 0.f && v.pos.y > 3.4f && v.pos.y < terrain::kAlpineGrassLimit &&
                    (!park || park->coverage(p) < .48f)) {
                    const float dry = float(.5 - noise::fbm(plan.seed()+0x6A, p/23., 2)
                                             - .55 * noise::fbm(plan.seed()+0x6B, p/88., 2));
                    data.litter = grassLitter(dry - .7f * riverMoisture(plan.island().watershed(), p, v.pos.y));
                }
                it = seen.emplace(key, data).first;
            }
            v.color *= glm::mix(glm::vec3(1.0f), kHeathTint, it->second.heath) * it->second.litter;
        }
        v.color *= climate * riverbankTint(plan.island().watershed(), p, v.pos.y);
        if (v.uv.y > 0.0f || v.pos.y < 2.5f) continue;
        const glm::vec2 onGrid = glm::clamp(glm::vec2(local / pitch), glm::vec2(0.0f), glm::vec2(quads));
        const glm::ivec2 lo = glm::min(glm::ivec2(onGrid), glm::ivec2(quads - 1));
        const glm::vec2 f = onGrid - glm::vec2(lo);
        const auto a = glm::mix(sample(lo.x, lo.y), sample(lo.x + 1, lo.y), f.x);
        const auto b = glm::mix(sample(lo.x, lo.y + 1), sample(lo.x + 1, lo.y + 1), f.x);
        const auto canopy = glm::mix(a, b, f.y);
        v.uv.y = -canopy.x;
        v.color *= meadowTint(canopy.z);
        // Fine slope occupies [0,1]. Pack pine density in steps of 2 so
        // pbr.vert can separate the two before raster interpolation.
        v.uv.x += 2.f * std::round(32.f * canopy.y);
    }
}

void addForest(std::vector<Plant>& out, const town::Plan& plan, grid::CellCoord cell, int lod) {
    const glm::dvec2 origin = grid::cellOrigin(cell);
                                                      
    const auto roadView = plan.roadsNear(cell, 40.0);
    std::vector<town::PlotView> plotViews;
    std::vector<const town::Plot*> plots;
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx) {
            const auto& view = plotViews.emplace_back(plan.plotsAt({cell.x + dx, cell.z + dz}));
            for (const auto& ref : view.plots) plots.push_back(ref.plot);
        }
                                                                                                
                                                                             
    const auto* park = plan.metroPark(town::layoutAt(origin + grid::kCellSize * .5));
    std::vector<std::pair<glm::dvec2,glm::dvec2>> tracks;
    for (const town::Track& track : plan.tracksIn(origin-10.,origin+grid::kCellSize+10.)) {
        if (glm::any(glm::greaterThan(track.lo,origin+grid::kCellSize+10.)) ||
            glm::any(glm::lessThan(track.hi,origin-10.))) continue;
        for (std::size_t k=1;k<track.pts.size();++k)
            tracks.emplace_back(track.pts[k-1],track.pts[k]);
    }
    const auto clear = [&](glm::dvec2 p, double room = 3.0) {
        if (onTrail(park, p, 2.75) || (park && park->onPitch(p, room + 3.))) return false;
        for (const auto& [road, id] : roadView.roads)
            for (std::size_t k = 1; k < road->pts.size(); ++k)
                if (town::segmentDistance(p, road->pts[k - 1], road->pts[k]) < road->halfCorridor() + room)
                    return false;
        for (const auto& [a,b] : tracks)
            if (town::segmentDistance(p,a,b)<town::kTrackHalf+2.5) return false;
        for (const town::Plot* q : plots) {
            const glm::dvec2 d = p - q->centre;
            if (std::abs(glm::dot(d, q->right())) < q->size.x * 0.5 + 2.0 &&
                std::abs(glm::dot(d, q->front)) < q->size.y * 0.5 + 2.0)
                return false;
        }
        return true;
    };

    if (plan.island().desert()) return desertPlants(out,plan,cell,lod,clear);
    const bool jungle=plan.island().jungle();
    if (lod < 2) addScrub(out, plan, cell, park, clear);
    Stands stands;
    const int n = int(grid::kCellSize / kForestPitch);
    const glm::ivec2 base = glm::ivec2(cell.x, cell.z) * n;
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {
            const glm::ivec2 g = base + glm::ivec2(i, j);
            static_assert(kForestPitch==ForestSample::pitch);
            ForestSample candidate(plan.seed(),g);
            const float u=candidate.chance;
            if (u>(jungle ? .99f : .85f)) continue;
            const glm::dvec2 p=(glm::dvec2(g)+candidate.offset)*kForestPitch;
            auto& r=candidate.random;
            const auto site = forestAt(plan, p);
            const float density = site.density;
            const auto bush = [&](glm::dvec2 q, Model tree, float scale, float tone) {
                const bool palmetto = isPalmModel(tree) && r.chance(0.6f);
                const Model b = palmetto ? pick(r, Model::PalmettoA, 2) : pick(r, Model::BushA, 3);
                out.push_back({b, {float(q.x - origin.x), float(plan.island().ground(q)), float(q.y - origin.y)},
                               r.uniform(0.0f, 2.0f * kPi), scale, glm::vec3(tone)});
            };
            if (u > density) {                                                                       
                if (lod < 2 && density > 0.03f && u < density + .39f - .29f * site.opening && clear(p))
                {
                    const auto lead=standAt(stands, plan, p).lead;
                    if (site.opening > .6f || site.stream > .3f) {
                        bush(p, lead, r.uniform(.65f, 1.28f), r.uniform(.85f, 1.1f));
                        continue;
                    }
                    const bool scrub = (!park || park->coverage(p) < .1f) &&
                        plan.metro().district(p) == town::District::Rural && town::hoodAt(plan.island(),plan.hoods(),p).hood < 0 &&
                        noise::gradient(plan.seed() + 711, p / 33.) > .13;
                    bush(p, lead, scrub ? r.uniform(1.7f, 2.7f) : r.uniform(1.f, 1.6f), r.uniform(.85f, 1.1f));
                    if (scrub || riverMoisture(plan.island().watershed(),p,plan.island().ground(p))>.28f)
                        for (int k=0;k<(scrub ? 2 : 4);++k) {
                            const auto q=p+glm::dvec2(r.uniform(-3.f,3.f),r.uniform(-3.f,3.f));
                            if (grid::cellAt(q.x,q.y)==cell && clear(q) && forestDensity(plan, q) > .02f)
                                bush(q,lead,r.uniform(.79f,1.55f),r.uniform(.87f,1.12f));
                        }
                }
                continue;
            }
            if (!clear(p)) continue;
            const double h = plan.island().ground(p);
            Stand st = standAt(stands, plan, p);
            if (site.stream > 0.f && r.chance(site.stream)) st.lead = leafyTree(r);
            Model m = r.chance(.89f) ? st.lead : forestTree(plan, p, h, r);
            if ((m == Model::LiveOakA || m == Model::LiveOakB) &&
                (town::hoodAt(plan.island(),plan.hoods(),p).hood >= 0 || plan.metro().district(p) != town::District::Rural) && r.chance(.38f))
                m = pick(r, Model::BroadleafA, 3);
            const float tone = r.uniform(0.85f, 1.1f);
            const float yaw = r.uniform(0.0f, 2.0f * kPi);
            float scale = glm::mix(0.55f, 1.75f, st.age) * r.uniform(0.75f, 1.16f);
            const auto age = rng::hash(plan.seed(), 0xC208, g.x, g.y);
            const bool garden = park && park->coverage(p) > .6f;
            if (isPineModel(m)) scale *= 1.f + .18f * glm::smoothstep(60.f, 240.f, float(h));
            if (!jungle && !isPalmModel(m) && age % 100 < (garden ? 16u : 4u) && h < 570.) {
                m = matureTree(m);
                scale = matureScale(m, 28.f + float((age >> 12) % 8));
            }
            const float wet = glm::smoothstep(.15f,.48f,float(terrain::outer::province(plan.seed(),p)));
            glm::vec3 tint(tone * r.uniform(.86f,1.23f),tone*(1.f+.14f*wet),tone * r.uniform(.81f,1.15f));
            if (jungle) rainforest::crown(m,scale,tint,st.age,tone,!garden &&
                plan.metro().district(p)==town::District::Rural && town::hoodAt(plan.island(),plan.hoods(),p).hood<0,r);
            if (!clear(p, std::max(3.0, 0.8 * double(crownRadius(m) * scale)))) continue;
            out.push_back({m, {float(p.x - origin.x), float(h), float(p.y - origin.y)}, yaw, scale, tint});

                                                                                               
                                                                             
            for (int k = 0; k < (lod < 2 ? 2 : 1); ++k) {
                if (!r.chance(jungle ? (k ? .82f : .68f) : (k==0 ? .24f+.49f*(1.f-st.age) : .59f))) continue;
                const float a = r.uniform(0.0f, 2.0f * kPi);
                const glm::dvec2 q = p + glm::dvec2(std::cos(a), std::sin(a)) * double(r.uniform(2.0f, 3.8f));
                if (!clear(q) || grid::cellAt(q.x, q.y) != cell || plan.waterReserved(q)) continue;
                if (k == 0)
                    out.push_back({jungle && r.chance(.44f) ? rainforest::canopy(plan,q,h,r) : st.lead, {float(q.x - origin.x), float(plan.island().ground(q)), float(q.y - origin.y)},
                                   r.uniform(0.0f, 2.0f * kPi), jungle ? r.uniform(.37f,.72f) : r.uniform(.28f,.45f), jungle ? tint : glm::vec3(tone)});
                else
                    bush(q, m, r.uniform(0.9f, 1.4f), tone);
            }
        }
                                                                                        
                                                                       
    Rng a(rng::hash(plan.seed(), 0xA9C1E, cell.x, cell.z));
    if (!a.chance(kAncientShare)) return;
    const glm::dvec2 p = origin + glm::dvec2(a.uniform(0.15f, 0.85f), a.uniform(0.15f, 0.85f)) * grid::kCellSize;
    const terrain::Island& island = plan.island();
    const double h = island.ground(p);
    const auto reg=town::hoodAt(island,plan.hoods(),p);
    if (reg.hood >= 0 || h < 5.0 || h > 200.0 || town::slopeAt(island, p) > 0.3 || forestDensity(plan, p) > 0.15f) return;
    if (plan.waterReserved(p)) return;
    if (plan.onAirfield(p, 60.0) || plan.onHarbour(p, 20.0) || plan.nearRail(p, 30.0) || !clear(p, 20.0)) return;
    const town::Land land = plan.land(p);
    if (land.cultivation > 0.5) {                                    
        const town::Farm f = plan.farmAt(p);
        const glm::ivec2 field = f.fieldOf(p);
        if (field == glm::ivec2(0) || town::cropOf(f, field) != town::Crop::Pasture) return;
    }
    const Model m = a.chance(0.5f) ? pick(a, Model::LiveOakA, 2) : pick(a, Model::BroadleafA, 3);
    out.push_back({m, {float(p.x - origin.x), float(h - 0.2), float(p.y - origin.y)}, a.uniform(0.0f, 2.0f * kPi),
                   a.uniform(2.4f, 3.0f), glm::vec3(a.uniform(0.85f, 0.95f), 0.9f, a.uniform(0.8f, 0.9f))});
}

}                  
