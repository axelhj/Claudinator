#include "gen/trails.hpp"
#include "gen/grass.hpp"
#include "quarry.hpp"
#include "gen/grass_corridors.hpp"
#include "gen/parcel_ground.hpp"
#include "gen/mews.hpp"
#include "gen/backlane.hpp"
#include "gen/meadow.hpp"
#include "gen/rural.hpp"
#include "gen/field_mesh.hpp"
#include "gen/terrain_mesh.hpp"
#include "gen/grass_style.hpp"
#include "gen/upland.hpp"
#include "gen/woodland_growth.hpp"
#include "terrain_outer.hpp"
#include "gen/river_surface.hpp"
#include "gen/city_ground.hpp"

#include "noise.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace gen {

namespace {
constexpr float kPi = 3.14159265f;
constexpr int kBlocks = GrassCorridors::blocks;
static_assert(int(grid::kCellSize / kGrassPitch + 0.5) == 320);

// City paving is a vertex weight on the terrain, interpolated on two
// triangles per quad. The grass mask otherwise samples only the centre
// of each 4 m block and misses a partially paved corner. Cache the
// terrain weights and only inspect individual tufts around those edges.
class Slabs {
    const int n;
    const double pitch;
    std::vector<float> weight;
    std::array<bool,kBlocks*kBlocks> near{};

    float sample(glm::dvec2 p) const {
        const auto q=glm::clamp(p/pitch,glm::dvec2(0.),glm::dvec2(n));
        const int i=std::min(n-1,int(q.x)),j=std::min(n-1,int(q.y));
        const auto k=j*(n+1)+i;
        const float u=float(q.x-i),v=float(q.y-j);
        const auto a=weight[k],b=weight[k+1],c=weight[k+n+2],d=weight[k+n+1];
        return u+v<=1.f ? a+(b-a)*u+(d-a)*v : c+(b-c)*(1.f-v)+(d-c)*(1.f-u);
    }
public:
    Slabs(const CityGround& city,glm::dvec2 origin,int count)
        : n(count),pitch(grid::kCellSize/count),weight((count+1)*(count+1)) {
        constexpr auto block=grid::kCellSize/kBlocks;
        for (int j=0;j<=n;++j) for (int i=0;i<=n;++i) {
            const auto v=glm::dvec2(i,j)*pitch;
            const auto h=city.paved(origin+v);
            weight[j*(n+1)+i]=h;
            if (h<.32f) continue;
            const auto lo=glm::max(glm::ivec2((v-pitch-1.3)/block),glm::ivec2(0));
            const auto hi=glm::min(glm::ivec2((v+pitch+1.3)/block),glm::ivec2(kBlocks-1));
            for (int z=lo.y;z<=hi.y;++z) for (int x=lo.x;x<=hi.x;++x) near[z*kBlocks+x]=true;
        }
    }

    bool covers(std::size_t slot,glm::dvec2 local) const {
        if (!near[slot]) return false;
        // Include the swept ends of the crossing strips, not just
        // their common root. Terrain starts blending to paving at .4.
        if (sample(local)>.32f) return true;
        constexpr glm::dvec2 offsets[]={{1.2,0.},{0.,1.2},{.85,.85},{.85,-.85}};
        for (const auto d:offsets)
            if (sample(local+d)>.36f || sample(local-d)>.36f) return true;
        return false;
    }
};
}              

void addGrass(std::vector<Plant>& out, const town::Plan& plan, grid::CellCoord cell,
              const std::vector<const town::Road*>& roads, const std::vector<Placement>& buildings,
              const std::vector<CropField>* planted) {
    const terrain::Island& island = plan.island();
    const glm::dvec2 origin = grid::cellOrigin(cell);
    const int tiles = cellTerrainQuads(island, cell, 0);
    const double tile = grid::kCellSize / tiles, block = grid::kCellSize / kBlocks;
    const GroundGrid gridHeights(island, origin, tile, tiles, tiles / grid::kCellTiles, 0);
    const auto H = [&](int i, int j) { return float(gridHeights(i, j)); };
    const auto heightAt = [&](glm::dvec2 local, float& slope,glm::vec2& grade) {
        const int i = std::clamp(int(local.x / tile), 0, tiles - 1), j = std::clamp(int(local.y / tile), 0, tiles - 1);
        const float fx = float(local.x / tile - i), fy = float(local.y / tile - j);
        const float a = H(i, j), b = H(i + 1, j), c = H(i + 1, j + 1), d = H(i, j + 1);
        slope = std::max({std::abs(b - a), std::abs(c - d), std::abs(d - a), std::abs(c - b)}) / float(tile);
        grade=(fx+fy<=1.f ? glm::vec2(b-a,d-a) : glm::vec2(c-d,c-b))/float(tile);
        return fx + fy <= 1.0f ? a + (b - a) * fx + (d - a) * fy
                               : c + (d - c) * (1.0f - fx) + (b - c) * (1.0f - fy);
    };

    constexpr float tuft = 1.08f;
    const auto lanes = farmLanesNear(plan,cell,buildings);
    const auto passages=mews::paths(buildings);
    const auto gaps=backlane::paths(buildings);
    const auto onLane = [&](glm::dvec2 q, float room) {
        for (const auto& gap:gaps) if (gap.covers(q,room)) return true;
        for (const auto& path:passages) if (path.covers(glm::vec2(q),room)) return true;
        return std::any_of(lanes.begin(),lanes.end(),[&](const auto& lane) { return lane.covers(q,room); });
    };
    std::vector<std::pair<glm::dvec2, glm::dvec2>> tracks;
    const auto nearCell = [&](glm::dvec2 lo, glm::dvec2 hi) {
        const double pad = block + town::kTrackHalf;
        return glm::all(glm::greaterThanEqual(hi + pad, origin)) &&
               glm::all(glm::lessThanEqual(lo - pad, origin + grid::kCellSize));
    };
    const double extent=block+town::kTrackHalf+.01;
    for (const town::Track& track : plan.tracksIn(origin-extent,origin+grid::kCellSize+extent)) {
        if (!nearCell(track.lo, track.hi)) continue;
        for (std::size_t k = 1; k < track.pts.size(); ++k) {
            const auto a = track.pts[k - 1], b = track.pts[k];
            if (nearCell(glm::min(a, b), glm::max(a, b))) tracks.emplace_back(a, b);
        }
    }

                                                                                      
    std::vector<std::uint8_t> mask(kBlocks * kBlocks, 1);
    const GrassCorridors corridors(origin,roads,plan.airfields(),mask);
    const auto strips=town::abandoned::sites(plan);
    const CityGround city(plan, cell);
    const Slabs slabs(city,origin,tiles);
    const auto* trail = plan.metroPark(town::layoutAt(origin + grid::kCellSize * .5));
    constexpr double reach=GrassCorridors::reach;
    for (int j = 0; j < kBlocks; ++j)
        for (int i = 0; i < kBlocks; ++i) {
            const glm::dvec2 p = origin + (glm::dvec2(i, j) + 0.5) * block;
            std::uint8_t& m = mask[std::size_t(j * kBlocks + i)];
            for (const auto& a:strips) if (a.paved(p,reach)) m=0;
            if (m && (city.pavedSquare(p,reach+.5) || city.paved(p)>.5f || corridors.paved(p) ||
                      plan.onHarbour(p,reach) || plan.nearRail(p,reach+6.))) m=0;
            if (m == 0 || plan.waterReserved(p)) { m = 0; continue; }
            if (std::any_of(tracks.begin(), tracks.end(), [&](const auto& segment) {
                    return town::segmentDistance(p, segment.first, segment.second) < reach + town::kTrackHalf + tuft;
                })) m |= 4;
            if (onLane(p-origin,float(reach)+tuft)) m |= 32;
            if (city.parkPlot(p) || (trail && trail->coverage(p) > .48f)) { m |= 8; continue; }
            // The urban mask uses ownership alone. Steep land can be
            // marked green by regionAt but retains the same owner.
            if (plan.metro().district(p)!=town::District::Rural ||
                town::hoodAt(island,plan.hoods(),p).hood>=0) m|=16;
        }

    // Include neighbouring yards crossing a cell seam. Bin once so each
    // tuft checks only buildings and paths that could reach it.
    struct Yard {
        const Placement* placement;
        Footprint bounds;
        bool mown;
        const town::ParcelRing<float>* paving;
    };
    constexpr int bins = 16;
    constexpr float width = float(grid::kCellSize / bins);
    std::vector<CropField> localFields;
    if (!planted) {
        forEachField(plan,cell,[&](const CropField& field) { localFields.push_back(field); });
        planted=&localFields;
    }
    std::array<std::vector<const CropField*>, bins * bins> crops;
    for (const auto& field : *planted) {
        glm::dvec2 lo(grid::kCellSize), hi(0.);
        for (const auto p : field.poly) {
            lo=glm::min(lo,p-origin);
            hi=glm::max(hi,p-origin);
        }
        const auto first=glm::clamp(glm::ivec2(lo/double(width)),glm::ivec2(0),glm::ivec2(bins-1));
        const auto last=glm::clamp(glm::ivec2(hi/double(width)),glm::ivec2(0),glm::ivec2(bins-1));
        for (int j=first.y; j<=last.y; ++j) for (int i=first.x; i<=last.x; ++i)
            crops[std::size_t(j*bins+i)].push_back(&field);
    }
    std::array<std::vector<Yard>, bins * bins> yards;
    std::vector<town::ParcelRing<float>> paved;
    paved.reserve(buildings.size());
    for (const auto& b : buildings) {
        const auto half = glm::max(glm::abs(b.lot.min),glm::abs(b.lot.max));
        const auto bounds=b.grounds().inset(-.3f);
        const auto foot=glm::max(glm::abs(bounds.min),glm::abs(bounds.max));
        const float reach = glm::length(glm::max(half,foot)) + std::max(b.walk.verge,b.drive.verge) + 5.f;
        const glm::ivec2 lo(glm::max(glm::floor((b.centre-reach)/width),glm::vec2(0)));
        const glm::ivec2 hi(glm::min(glm::floor((b.centre+reach)/width),glm::vec2(bins-1)));
        const auto ring=parcel::pavingRing(b);
        const Yard yard{&b,bounds,b.mownLawn(),ring.count ? &paved.emplace_back(ring) : nullptr};
        for (int j=lo.y; j<=hi.y; ++j) for (int i=lo.x; i<=hi.x; ++i)
            yards[std::size_t(j*bins+i)].push_back(yard);
    }
    const std::uint64_t seed = plan.seed();
    const int n = 320;
    const bool nearPond = !island.ponds().near(origin + grid::kCellSize * .5).empty();
    std::array<glm::vec2, (kBlocks + 1) * (kBlocks + 1)> wet{};
    const auto at = [&](int x, int z) -> glm::vec2& { return wet[std::size_t(z * (kBlocks + 1) + x)]; };
    for (int j = 0; j <= kBlocks; ++j) for (int i = 0; i <= kBlocks; ++i) {
        const auto p = origin + glm::dvec2(i, j) * block;
        at(i,j) = {float(noise::fbm(seed + 0x6B, p / 88., 2) + .75 * terrain::outer::province(seed, p)),
                   meadowAt(island,p).opening};
    }
    const auto* quarry=island.quarryNear(cell);
    const woodland::Understory floor(out,island.jungle());
    const glm::ivec2 base = glm::ivec2(cell.x, cell.z) * n;
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {
            const glm::dvec2 local = (glm::dvec2(i, j) + 0.5) * kGrassPitch;
            const auto slot=std::size_t(int(local.y/block)*kBlocks+int(local.x/block));
            const std::uint8_t m=mask[slot];
            if (m == 0) continue;
            Rng r(rng::hash(seed, 0x6A55, base.x + i, base.y + j));
            const glm::dvec2 q = local + glm::dvec2(r.uniform(-0.4f, 0.4f), r.uniform(-0.4f, 0.4f)) * kGrassPitch;
            if (slabs.covers(slot,q) || ((m & 32) && onLane(q,tuft))) continue;
            const glm::dvec2 p = origin + q;
            if (quarry && !quarry->clearOf(p,tuft)) continue;
            const auto bin = std::size_t((j / (n/bins))*bins + i / (n/bins));
            if (std::any_of(crops[bin].begin(),crops[bin].end(),[&](const auto* field) {
                return town::insideParcel(field->poly,p);
            })) continue;
            if (onTrail(trail, p, 1.95)) continue;
            const auto pool=island.smallLake(p,3.8);
            const auto* pond=pool ? &*pool : nearPond ? island.ponds().at(p,3.8) : nullptr;
            if (pond && pond->bank(p) < .7) continue;
            float slope = 0.0f;
            glm::vec2 grade;
            const float y = heightAt(q, slope,grade);
            if (y < 3.4f || y >= terrain::kAlpineGrassLimit) continue;
            const float habitat=upland::tufts(y,slope,grade);
            if (habitat<1.f && !r.chance(habitat)) continue;
                                                 
            const double patch = noise::fbm(seed + 0x6A, p / 23.0, 2);
            const glm::ivec2 k(q / block);
            const glm::vec2 t(glm::fract(q / block));
            const auto cover = glm::mix(glm::mix(at(k.x,k.y), at(k.x+1,k.y), t.x),
                                          glm::mix(at(k.x,k.y+1), at(k.x+1,k.y+1), t.x), t.y);
            const float worn = (m & 2) != 0 ? 0.12f : 0.0f;
            const float clumps = float(noise::gradient(seed + 0x6C, p / 4.5));
            if ((m&2) && !corridors.clear(slot,p)) continue;
            if ((m & 4) != 0) {
                double d = 1e6;
                for (const auto& [a, b] : tracks) d = std::min(d, town::segmentDistance(p, a, b));
                if (d < town::kTrackHalf + tuft) continue;
            }
            const glm::vec2 f(q);
            bool inside = false, lawn = false;
            for (const auto& yard : yards[bin]) {
                const auto& b = *yard.placement;
                const glm::vec2 d = f - b.centre, right(b.forward.y, -b.forward.x);
                const glm::vec2 l(glm::dot(d, right), glm::dot(d, b.forward));
                if (yard.paving && yard.paving->contains(l,-tuft)) { inside=true; break; }
                if (yard.mown) {
                    const glm::vec2 offset(glm::dot(d,b.walk.right()), glm::dot(d,b.walk.front));
                    lawn |= glm::all(glm::lessThan(glm::abs(offset), b.lawnHalf()));
                }
                inside=(b.patio.present() && b.patio.distance(l)<.25f) ||
                       b.walk.covers(d,.20f) || b.drive.covers(d,.53f) ||
                       (glm::all(glm::greaterThan(l,yard.bounds.min)) && glm::all(glm::lessThan(l,yard.bounds.max)));
                if (inside) break;
            }
            if (inside) continue;
            const auto river = island.watershed().sample(p);
            if (river && river->kind == terrain::Watercourse::Stream && river->signedBankDistance < .6) continue;
            const float damp = river ? riverMoisture(*river, y) : 0.0f;
            const bool wetReeds = pond || (river && (m & 15) == 1 && river->signedBankDistance >= 0.0 &&
                                            river->signedBankDistance < 8.0 && damp > 0.65f);
            if (wetReeds && r.chance(std::clamp(float(patch) * 1.6f + (pond ? .19f : -.03f), 0.0f, 0.63f))) {
                out.push_back({Model::Reeds, {f.x, y, f.y}, r.uniform(0.0f, 2.0f * kPi),
                               r.uniform(0.85f, 1.35f), {1.0f, 1.0f, 1.0f}});
                continue;
            }
            const float stream = river ? streamBank(*river) : 0.f;
            if (river && stream == 0.f && river->signedBankDistance < 6. && damp > .72f && patch < .43) continue;
            const bool natural = (m & ~32u) == 1 && y < 670.f && !lawn;
            const float meadow = natural ? std::max(cover.y, stream) : 0.f;
            const float dry = std::clamp(.50f - float(patch) - .55f * cover.x - .70f * damp +
                                         .70f * slope + r.uniform(-.15f, .15f), 0.f, 1.f) * (1.f - .86f * meadow);
            const bool pitch = trail && trail->onPitch(p, 2.);
            using Layer=woodland::Understory::Layer;
            const auto layer=!pitch && !lawn && (m & ~32u)==1 ?
                floor.scatter(out,r,{f.x,y,f.y},grade,float(patch),clumps,damp) : Layer::Grass;
            if (layer==Layer::Soil || layer==Layer::Plant) continue;
            const auto style = grassStyle(pitch || lawn, m & 8, (m & 22) != 0 || y > 670.f, dry, damp);
            const bool meadowInterior = natural && ((!pond && !river) || meadow > .5f);
            if (!r.chance(grassCoverage(style, .23f * clumps + .12f * float(patch) - worn, meadowInterior))) continue;
            const bool stripe = pitch && (int(std::floor(glm::dot(p - *trail->pitch, trail->along) / 4.)) & 1);
            auto grass = grassPlant(style, r, {f.x, y, f.y}, clumps, stripe);
            if (meadow > 0.f && style == GrassStyle::Tall) {
                const float gold = meadow * glm::smoothstep(-.42f, .28f, clumps - float(patch));
                grass.tint *= glm::mix(glm::vec3(1.f), glm::vec3(1.64f, 1.09f, .88f), gold);
                grass.scale *= 1.f + .18f * meadow;
            }
            if (layer==Layer::Glade) woodland::Understory::glade(grass,r,float(patch),clumps);
            if (!lawn && !pitch && y>260.f) {
                const float turf=glm::smoothstep(260.f,580.f,y)*glm::smoothstep(.10f,.28f,glm::length(grade));
                grass.tint*=glm::mix(glm::vec3(1.f),glm::vec3(1.32f,1.17f,.84f),turf);
                grass.scale*=1.f-.19f*turf;
            }
            grass.pitch=grade.x;
            grass.roll=grade.y;
            out.push_back(grass);
        }
}

}                  
