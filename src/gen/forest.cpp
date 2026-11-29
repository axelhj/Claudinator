#include "gen/forest.hpp"

#include "noise.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace gen {
namespace {

constexpr float kPi = 3.14159265f;
static_assert(int(grid::kCellSize) % int(kForestPitch) == 0);

Model pick(Rng& r, Model first, int count) { return Model(int(first) + int(r.below(std::uint32_t(count)))); }

// The tree at p: by the coast, up the mountains, or from the local species mix.
Model forestTree(const town::Plan& plan, glm::dvec2 p, double height, Rng& r) {
    const terrain::Island& island = plan.island();
    const double shore = island.shore(p);
    if (shore < 220.0 && height < 12.0) {
        const float u = r.uniform();
        return u < 0.55f ? pick(r, Model::PalmA, 3) : u < 0.85f ? pick(r, Model::LiveOakA, 2)
                                                                : pick(r, Model::BroadleafA, 3);
    }
    const double mountain = island.sample(p).weight[std::size_t(terrain::Landscape::Mountains)];
    if (height > 90.0 || mountain > 0.5) return r.chance(0.85f) ? pick(r, Model::PineA, 3) : pick(r, Model::BroadleafA, 3);
    // Patches a few hundred metres across lean to pine, to broadleaf or to live oak.
    const double n = noise::fbm(rng::hash(plan.seed(), 0xF0E5), p / 350.0, 2);
    const float pine = float(std::clamp(0.2 + n, 0.05, 0.7)), oak = float(std::clamp(0.15 - n, 0.05, 0.4));
    const float u = r.uniform();
    return u < pine ? pick(r, Model::PineA, 3) : u < pine + oak ? pick(r, Model::LiveOakA, 2)
                                                                : pick(r, Model::BroadleafA, 3);
}

// A stand: the Voronoi cell of a jittered kStand grid; one species leads it and all its trees
// share an age (young stands are small trees, old ones big).
struct Stand {
    Model lead;
    float age;  // 0 young .. 1 old
};
constexpr double kStand = 70.0;  // m

Stand standAt(const town::Plan& plan, glm::dvec2 p) {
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
    Rng r(rng::hash(plan.seed(), 0x57B, pick.x, pick.y));
    const Model lead = forestTree(plan, centre, plan.island().ground(centre), r);
    return {lead, r.uniform()};
}

}  // namespace

float forestDensity(const town::Plan& plan, glm::dvec2 p) {
    const terrain::Island& island = plan.island();
    const double h = island.ground(p);
    if (h < 2.5 || h > 280.0) return 0.0f;  // beach, sea, bare peaks
    if (town::slopeAt(island, p) > 0.8) return 0.0f;  // cliffs
    const town::Region r = plan.region(p);
    if (r.hood == 0 && glm::length(p - grid::kTownCentre) < town::kPlazaClear + 30.0) return 0.0f;
    if (plan.onAirfield(p, 30.0) || plan.nearRail(p, 14.0)) return 0.0f;
    const town::Land land = r.hood < 0 && !r.green ? plan.land(p) : town::Land{};
    const bool built = r.hood >= 0 && !r.green, farmed = r.hood < 0 && !r.green && land.cultivation > 0.5;
    bool pasture = false;  // farmland: only pasture fields (not the farmyard) take trees
    if (farmed) {
        const town::Farm f = plan.farmAt(p);
        const glm::ivec2 field = f.fieldOf(p);
        pasture = field != glm::ivec2(0) && town::cropOf(f, field) == town::Crop::Pasture;
        if (!pasture) return 0.0f;
    }
    // Groves: blobs of a noise field (a finer one ragging their edges), much likelier near a
    // neighbourhood's border, so they gather round it with gaps and spill out in tongues
    // rather than draw its outline. Full where the field is well over its threshold.
    const std::uint64_t gs = rng::hash(plan.seed(), 0x6E0E);
    const double g = noise::fbm(gs, p / 200.0, 3) + 0.3 * noise::fbm(gs + 1, p / 35.0, 2);
    double near = 1.0 - glm::smoothstep(0.0, kGroveReach, r.edge);
    if (built) near *= 1.0 - glm::smoothstep(0.6 * kGroveInto, kGroveInto, r.edge);
    const double grove = glm::smoothstep(0.0, 0.25, g + 0.55 * near - 0.3);
    if (built || (pasture && h < 60.0)) return float(0.85 * grove);
    // Wild land (and upland pasture): stands thinned by noise a few hundred metres across,
    // warped by a finer one; pine-clad slopes up high; none on open heath (wild.hpp).
    const std::uint64_t s = rng::hash(plan.seed(), 0xF0E);
    const double n = noise::fbm(s, p / 260.0, 3) + 0.35 * noise::fbm(s + 1, p / 60.0, 2);
    const double mountain = 0.35 * glm::smoothstep(40.0, 120.0, h);
    const double wild = std::clamp((n + 0.25 + mountain) * 1.6, 0.0, 0.85) * (1.0 - glm::smoothstep(0.3, 0.7, land.heath));
    // The greenbelt strip itself is grove only (no ring of wild noise round every suburb).
    return float(std::max(0.85 * grove, r.edge < town::kGreenbelt && !pasture ? 0.0 : wild));
}

void tintHeath(std::vector<Vertex>& v, std::size_t first, const town::Plan& plan, grid::CellCoord cell) {
    const glm::dvec2 origin = grid::cellOrigin(cell);
    // Most of the world is farmed or none of a cell is heath: test its corners and middle first.
    bool any = false;
    for (const glm::dvec2 f : {glm::dvec2(0.0), glm::dvec2(1.0, 0.0), glm::dvec2(0.0, 1.0), glm::dvec2(1.0), glm::dvec2(0.5)})
        any = any || plan.land(origin + f * grid::kCellSize).cultivation < 1.0;
    if (!any) return;
    std::unordered_map<std::uint64_t, float> seen;  // per grid point (vertices repeat)
    for (std::size_t i = first; i < v.size(); ++i) {
        if (v[i].material != std::uint32_t(Material::Ground)) continue;
        const glm::dvec2 p = origin + glm::dvec2(v[i].pos.x, v[i].pos.z);
        const std::uint64_t key = grid::pack(int(std::lround(p.x * 2.0)), int(std::lround(p.y * 2.0)));
        auto it = seen.find(key);
        if (it == seen.end()) it = seen.emplace(key, float(plan.land(p).heath)).first;
        v[i].color *= glm::mix(glm::vec3(1.0f), kHeathTint, it->second);
    }
}

void addForest(std::vector<Plant>& out, const town::Plan& plan, grid::CellCoord cell, int lod) {
    const glm::dvec2 origin = grid::cellOrigin(cell);
    // Roads and plots that could reach into the cell.
    const glm::dvec2 mn = origin - 40.0, mx = origin + grid::kCellSize + 40.0;
    std::vector<const town::Road*> roads;
    for (const town::Road& road : plan.roads().roads) {
        glm::dvec2 lo(1e18), hi(-1e18);
        for (const glm::dvec2& q : road.pts) lo = glm::min(lo, q), hi = glm::max(hi, q);
        if (lo.x <= mx.x && hi.x >= mn.x && lo.y <= mx.y && hi.y >= mn.y) roads.push_back(&road);
    }
    std::vector<const town::Plot*> plots;
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx)
            for (const std::uint32_t i : plan.plotsIn({cell.x + dx, cell.z + dz})) plots.push_back(&plan.plots()[i]);
    // Clear of the roads by `room` (a tree: most of its crown, so none reaches over a highway's
    // deck where it rides up a slope or a bridge), the tracks and the plots.
    const auto clear = [&](glm::dvec2 p, double room = 3.0) {
        for (const town::Road* road : roads)
            for (std::size_t k = 1; k < road->pts.size(); ++k)
                if (town::segmentDistance(p, road->pts[k - 1], road->pts[k]) < road->halfCorridor() + room)
                    return false;
        if (town::trackDistance(plan.tracks(), p, 10.0) < town::kTrackHalf + 2.5) return false;
        for (const town::Plot* q : plots) {
            const glm::dvec2 d = p - q->centre;
            if (std::abs(glm::dot(d, q->right())) < q->size.x * 0.5 + 2.0 &&
                std::abs(glm::dot(d, q->front)) < q->size.y * 0.5 + 2.0)
                return false;
        }
        return true;
    };

    const int n = int(grid::kCellSize / kForestPitch);
    const glm::ivec2 base = glm::ivec2(cell.x, cell.z) * n;
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {
            const glm::ivec2 g = base + glm::ivec2(i, j);
            Rng r(rng::hash(plan.seed(), 0xF0, g.x, g.y));
            const float u = r.uniform();
            if (u > 0.85f) continue;  // cheap early out before any terrain sampling
            const glm::dvec2 p = (glm::dvec2(g) + glm::dvec2(r.uniform(0.1f, 0.9f), r.uniform(0.1f, 0.9f))) * kForestPitch;
            const float density = forestDensity(plan, p);
            const auto bush = [&](glm::dvec2 q, Model tree, float scale, float tone) {
                const bool palmetto = tree >= Model::PalmA && tree <= Model::PineC && r.chance(0.6f);
                const Model b = palmetto ? pick(r, Model::PalmettoA, 2) : pick(r, Model::BushA, 3);
                out.push_back({b, {float(q.x - origin.x), float(plan.island().ground(q)), float(q.y - origin.y)},
                               r.uniform(0.0f, 2.0f * kPi), scale, glm::vec3(tone)});
            };
            if (u > density) {  // shrubby edges: the thin band just outside a stand, near the camera
                if (lod == 0 && density > 0.03f && u < density + 0.2f && clear(p))
                    bush(p, standAt(plan, p).lead, r.uniform(1.0f, 1.6f), r.uniform(0.85f, 1.1f));
                continue;
            }
            if (!clear(p)) continue;
            const double h = plan.island().ground(p);
            const Stand st = standAt(plan, p);
            const Model m = r.chance(0.8f) ? st.lead : forestTree(plan, p, h, r);
            const float tone = r.uniform(0.85f, 1.1f);
            const float yaw = r.uniform(0.0f, 2.0f * kPi), scale = glm::mix(0.6f, 1.35f, st.age) * r.uniform(0.85f, 1.15f);
            const glm::vec3 tint(tone * r.uniform(0.9f, 1.05f), tone, tone * r.uniform(0.85f, 1.0f));
            if (!clear(p, std::max(3.0, 0.8 * double(crownRadius(m) * scale)))) continue;
            out.push_back({m, {float(p.x - origin.x), float(h), float(p.y - origin.y)}, yaw, scale, tint});
            if (lod > 0) continue;
            // Understorey near the camera: a sapling of the stand (more in young stands) and a
            // bush (palmettos by the coast and under pines) beside the tree.
            for (int k = 0; k < 2; ++k) {
                if (!r.chance(k == 0 ? 0.1f + 0.35f * (1.0f - st.age) : 0.35f)) continue;
                const float a = r.uniform(0.0f, 2.0f * kPi);
                const glm::dvec2 q = p + glm::dvec2(std::cos(a), std::sin(a)) * double(r.uniform(2.0f, 3.8f));
                if (!clear(q) || grid::cellAt(q.x, q.y) != cell) continue;
                if (k == 0)
                    out.push_back({st.lead, {float(q.x - origin.x), float(plan.island().ground(q)), float(q.y - origin.y)},
                                   r.uniform(0.0f, 2.0f * kPi), r.uniform(0.28f, 0.45f), glm::vec3(tone)});
                else
                    bush(q, m, r.uniform(0.9f, 1.4f), tone);
            }
        }
    // Now and then an ancient tree, very tall, alone on open country (pasture, heath, a
    // meadow), never in a crop field or a wood. The same at every LOD.
    Rng a(rng::hash(plan.seed(), 0xA9C1E, cell.x, cell.z));
    if (!a.chance(kAncientShare)) return;
    const glm::dvec2 p = origin + glm::dvec2(a.uniform(0.15f, 0.85f), a.uniform(0.15f, 0.85f)) * grid::kCellSize;
    const terrain::Island& island = plan.island();
    const double h = island.ground(p);
    const town::Region reg = plan.region(p);
    if (reg.hood >= 0 || h < 5.0 || h > 200.0 || town::slopeAt(island, p) > 0.3 || forestDensity(plan, p) > 0.15f) return;
    if (plan.onAirfield(p, 60.0) || plan.nearRail(p, 30.0) || !clear(p, 20.0)) return;
    const town::Land land = plan.land(p);
    if (land.cultivation > 0.5) {  // farmland: only out on a pasture
        const town::Farm f = plan.farmAt(p);
        const glm::ivec2 field = f.fieldOf(p);
        if (field == glm::ivec2(0) || town::cropOf(f, field) != town::Crop::Pasture) return;
    }
    const Model m = a.chance(0.5f) ? pick(a, Model::LiveOakA, 2) : pick(a, Model::BroadleafA, 3);
    out.push_back({m, {float(p.x - origin.x), float(h - 0.2), float(p.y - origin.y)}, a.uniform(0.0f, 2.0f * kPi),
                   a.uniform(2.4f, 3.0f), glm::vec3(a.uniform(0.85f, 0.95f), 0.9f, a.uniform(0.8f, 0.9f))});
}

void addCanopy(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod) {
    if (lod < 2) return;
    constexpr int n = 16;  // quads per side
    constexpr double step = grid::kCellSize / n;
    const glm::dvec2 origin = grid::cellOrigin(cell);
    const std::uint64_t seed = rng::hash(plan.seed(), 0xCA70);
    std::vector<glm::vec3> pos((n + 1) * (n + 1));
    std::vector<float> cover(pos.size());
    bool any = false;
    for (int j = 0; j <= n; ++j)
        for (int i = 0; i <= n; ++i) {
            const glm::dvec2 p = origin + glm::dvec2(i, j) * step;
            const float c = glm::smoothstep(0.1f, 0.35f, forestDensity(plan, p));
            const double g = plan.island().ground(p);
            const double lump = 2.5 * noise::fbm(seed, p / 40.0, 2);
            const float h = float(g + (c > 0.0f ? double(c) * (kCanopyHeight + lump) : -2.0));
            const std::size_t k = std::size_t(j * (n + 1) + i);
            pos[k] = {float(i * step), c > 0.0f ? h : float(g) - 2.0f, float(j * step)};
            cover[k] = c;
            any = any || c > 0.0f;
        }
    if (!any) return;
    const auto at = [&](int i, int j) {
        return pos[std::size_t(std::clamp(j, 0, n) * (n + 1) + std::clamp(i, 0, n))];
    };
    const auto normal = [&](int i, int j) {
        return glm::normalize(glm::cross(at(i, j + 1) - at(i, j - 1), at(i + 1, j) - at(i - 1, j)));
    };
    const glm::vec3 tint(0.5f, 0.6f, 0.45f);
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {
            const int c[4][2] = {{i, j}, {i, j + 1}, {i + 1, j + 1}, {i + 1, j}};  // ccw from above
            float most = 0.0f;
            for (const auto& q : c) most = std::max(most, cover[std::size_t(q[1] * (n + 1) + q[0])]);
            if (most <= 0.0f) continue;
            for (int k : {0, 1, 2, 0, 2, 3}) {
                const glm::vec3 p = at(c[k][0], c[k][1]);
                out.push_back({p, normal(c[k][0], c[k][1]), {p.x, p.z}, tint,
                               std::uint32_t(Material::Leaves), 0u});
            }
        }
}

}  // namespace gen
