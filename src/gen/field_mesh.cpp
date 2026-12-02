#include "gen/field_mesh.hpp"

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

// The cell's terrain grid at the LOD, as addTerrain builds it (heights and vertex normals).
struct TerrainGrid {
    int n;
    double step;
    std::vector<double> h;  // (n + 3)², one ring outside the cell

    TerrainGrid(const terrain::Island& island, P2 origin, int lod)
        : n(terrainQuads(lod)), step(grid::kCellSize / n), h(std::size_t((n + 3) * (n + 3))) {
        for (int j = 0; j < n + 3; ++j)
            for (int i = 0; i < n + 3; ++i)
                h[std::size_t(j * (n + 3) + i)] = island.ground(origin + P2(i - 1, j - 1) * step);
    }
    double H(int i, int j) const { return h[std::size_t((j + 1) * (n + 3) + (i + 1))]; }
    // The height at cell-local p on the terrain's triangles (split as in drape).
    double at(P2 p) const {
        const int i = std::clamp(int(std::floor(p.x / step)), 0, n - 1), j = std::clamp(int(std::floor(p.y / step)), 0, n - 1);
        const double fx = p.x / step - i, fy = p.y / step - j;
        const double a = H(i, j), b = H(i + 1, j), c = H(i + 1, j + 1), d = H(i, j + 1);
        return fx + fy <= 1.0 ? a + (b - a) * fx + (d - a) * fy : c + (d - c) * (1.0 - fx) + (b - c) * (1.0 - fy);
    }
    glm::vec3 normal(int i, int j) const {
        return glm::normalize(glm::vec3(float(H(i - 1, j) - H(i + 1, j)), float(2.0 * step),
                                        float(H(i, j - 1) - H(i, j + 1))));
    }
};

double segmentGap(P2 a, P2 b, P2 c, P2 d) {  // between segments a-b and c-d
    if (town::segmentCross(a, b, c, d)) return 0.0;
    return std::min({town::segmentDistance(a, c, d), town::segmentDistance(b, c, d),
                     town::segmentDistance(c, a, b), town::segmentDistance(d, a, b)});
}

// The convex polygon (world) comes within `gap` of a track.
bool nearTrack(const std::vector<town::Track>& tracks, const std::vector<P2>& poly, double gap) {
    P2 pl(1e9), ph(-1e9);
    for (const P2 p : poly) pl = glm::min(pl, p), ph = glm::max(ph, p);
    for (const town::Track& t : tracks) {
        if (t.hi.x < pl.x - gap || t.lo.x > ph.x + gap || t.hi.y < pl.y - gap || t.lo.y > ph.y + gap) continue;
        for (std::size_t k = 1; k < t.pts.size(); ++k) {
            const P2 a = t.pts[k - 1], b = t.pts[k];
            bool inside = true;  // a inside the polygon (either winding)
            double sign = 0.0;
            for (std::size_t e = 0; e < poly.size() && inside; ++e) {
                const double c = cross(poly[(e + 1) % poly.size()] - poly[e], a - poly[e]);
                if (sign == 0.0) sign = c;
                else inside = c * sign >= 0.0;
            }
            if (inside) return true;
            for (std::size_t e = 0; e < poly.size(); ++e)
                if (segmentGap(a, b, poly[e], poly[(e + 1) % poly.size()]) < gap) return true;
        }
    }
    return false;
}

}  // namespace

void forEachField(const town::Plan& plan, grid::CellCoord cell, const std::function<void(const CropField&)>& fn) {
    const P2 o = grid::cellOrigin(cell), mx = o + grid::kCellSize;
    const int i0 = int(std::floor(o.x / town::kFarmPitch)) - 1, i1 = int(std::floor(mx.x / town::kFarmPitch)) + 1;
    const int j0 = int(std::floor(o.y / town::kFarmPitch)) - 1, j1 = int(std::floor(mx.y / town::kFarmPitch)) + 1;
    for (int fj = j0; fj <= j1; ++fj)
        for (int fi = i0; fi <= i1; ++fi) {
            const town::Farm f = town::farm(plan.seed(), fi, fj);
            P2 lo(1e9), hi(-1e9);
            for (int k = 0; k < 4; ++k) {
                const P2 l = f.local(o + P2(k & 1, k >> 1) * grid::kCellSize);
                lo = glm::min(lo, l), hi = glm::max(hi, l);
            }
            for (int b = int(std::floor(lo.y)); b <= int(std::floor(hi.y)); ++b)
                for (int a = int(std::floor(lo.x)); a <= int(std::floor(hi.x)); ++a) {
                    const town::Crop crop = town::cropOf(f, {a, b});
                    if (crop == town::Crop::Pasture) continue;
                    const P2 m = kFieldMargin / f.field;
                    const std::vector<P2> poly{f.pos(a + m.x, b + m.y), f.pos(a + 1 - m.x, b + m.y),
                                               f.pos(a + 1 - m.x, b + 1 - m.y), f.pos(a + m.x, b + 1 - m.y)};
                    P2 pl(1e9), ph(-1e9);
                    for (const P2 p : poly) pl = glm::min(pl, p), ph = glm::max(ph, p);
                    if (ph.x <= o.x || pl.x >= mx.x || ph.y <= o.y || pl.y >= mx.y) continue;
                    // The whole field must be this farm's farmland, off the main roads.
                    bool ok = true;
                    for (int k = 0; k < 9 && ok; ++k) {
                        const P2 q = glm::mix(glm::mix(poly[0], poly[1], 0.5 * (k % 3)),
                                              glm::mix(poly[3], poly[2], 0.5 * (k % 3)), 0.5 * (k / 3));
                        ok = plan.farmAt(q) == f && plan.farmland(q) &&
                             town::distanceToMainRoad(plan.roads(), q) > town::kArterialWidth * 0.5 + 3.0;
                    }
                    if (!ok || nearTrack(plan.tracks(), poly, town::kTrackHalf + 0.3)) continue;
                    Rng r(rng::hash(f.seed, a, b, 7));
                    const P2 along = r.chance(0.5f) ? f.u : f.v;
                    fn(CropField{poly, along, P2(-along.y, along.x), f.site, crop, rng::hash(f.seed, a, b, 9)});
                }
        }
}

void addFields(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod) {
    const P2 o = grid::cellOrigin(cell);
    const double lift = lod == 0 ? 0.04 : lod == 1 ? 0.1 : 0.3;
    std::optional<TerrainGrid> tg;
    forEachField(plan, cell, [&](const CropField& fl) {
        if (!tg) tg.emplace(plan.island(), o, lod);
        const glm::vec3 tint = town::cropColour(fl.crop) * 2.0f;
        std::vector<P2> local;
        for (const P2 p : fl.poly) local.push_back(p - o);
        drape::polygon(out, *tg, local, lift, [&](P2 p, double y, glm::vec3 n) {
            const P2 w = p + o - fl.site;
            return Vertex{{float(p.x), float(y), float(p.y)}, n, {float(glm::dot(w, fl.across)), float(glm::dot(w, fl.along))},
                          tint, std::uint32_t(Material::Crop), 0};
        });
    });
}

void addCropPlants(std::vector<Plant>& out, const town::Plan& plan, grid::CellCoord cell,
                   const std::vector<const town::Road*>& roads) {
    const P2 o = grid::cellOrigin(cell);
    std::optional<TerrainGrid> tg;
    forEachField(plan, cell, [&](const CropField& fl) {
        if (fl.crop == town::Crop::Ploughed || fl.crop == town::Crop::Pasture) return;
        if (!tg) tg.emplace(plan.island(), o, 0);
        const bool greens = fl.crop == town::Crop::Greens;
        // Greens: a head every 0.55 m on each row; wheat and hay: a clump over two rows a metre long.
        const double rowStep = greens ? kCropRow : 2.0 * kCropRow, step = greens ? 0.55 : 1.0;
        P2 lo(1e9), hi(-1e9);
        for (const P2 p : fl.poly) {
            const P2 w = p - fl.site, l(glm::dot(w, fl.across), glm::dot(w, fl.along));
            lo = glm::min(lo, l), hi = glm::max(hi, l);
        }
        // Roads crossing the field (country roads may: their decks hide its ground, not plants).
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
                const double c = road->halfCorridor() + 3.0;  // and its verge, out to the fences
                if (std::max(a.x, b.x) + c < pl.x || std::min(a.x, b.x) - c > ph.x || std::max(a.y, b.y) + c < pl.y ||
                    std::min(a.y, b.y) - c > ph.y)
                    continue;
                segs.push_back({a, b, c});
            }
        const float yaw = std::atan2(-float(fl.along.y), float(fl.along.x));  // the model's +x along the row
        const glm::vec3 tint = fl.crop == town::Crop::Wheat ? glm::vec3(4.6f, 2.5f, 1.1f)
                               : fl.crop == town::Crop::Hay ? glm::vec3(2.6f, 1.9f, 1.0f)
                                                            : glm::vec3(1.25f, 1.35f, 1.0f);
        for (int k = int(std::ceil(lo.x / rowStep)); k * rowStep <= hi.x; ++k)
            for (int m = int(std::ceil(lo.y / step)); m * step <= hi.y; ++m) {
                Rng r(rng::hash(fl.seed, k, m));
                const P2 p = fl.site + fl.across * (k * rowStep + r.uniform(-0.04f, 0.04f)) +
                             fl.along * (m * step + r.uniform(-0.12f, 0.12f) * step);
                const P2 l = p - o;
                if (l.x < 0.0 || l.y < 0.0 || l.x >= grid::kCellSize || l.y >= grid::kCellSize) continue;
                bool inside = true;  // the field's polygon is convex
                double sign = 0.0;
                for (std::size_t e = 0; e < fl.poly.size() && inside; ++e) {
                    const double c = cross(fl.poly[(e + 1) % fl.poly.size()] - fl.poly[e], p - fl.poly[e]);
                    if (sign == 0.0) sign = c;
                    else inside = c * sign >= 0.0;
                }
                if (!inside || r.chance(0.04f)) continue;  // a few gaps
                bool clear = true;
                for (const Seg& sg : segs) clear = clear && town::segmentDistance(p, sg.a, sg.b) > sg.clear;
                if (!clear) continue;
                out.push_back({greens ? Model::CropHead : Model::CropStalks, {float(l.x), float(tg->at(l)), float(l.y)},
                               yaw + (greens ? r.uniform(0.0f, 6.283f) : r.chance(0.5f) ? 3.1416f : 0.0f),
                               r.uniform(0.85f, 1.15f) * (fl.crop == town::Crop::Hay ? 0.65f : 1.0f), tint * r.uniform(0.9f, 1.1f)});
            }
    });
}

void addTracks(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod) {
    const P2 o = grid::cellOrigin(cell), mx = o + grid::kCellSize;
    const double lift = lod == 0 ? 0.05 : lod == 1 ? 0.12 : 0.32;  // just over the crop fields
    std::optional<TerrainGrid> tg;
    constexpr double half = town::kTrackHalf;
    const auto normal = [](P2 d) {
        const double len = glm::length(d);
        return len > 1e-6 ? P2(-d.y, d.x) / len : P2(0.0);
    };
    for (const town::Track& t : plan.tracks()) {
        if (glm::any(glm::lessThan(t.hi + half, o)) || glm::any(glm::greaterThan(t.lo - half, mx))) continue;
        const auto seed = rng::hash(plan.seed(), t.farmI, t.farmJ);
        for (std::size_t k = 1; k < t.pts.size(); ++k) {
            const P2 a = t.pts[k - 1], b = t.pts[k], side = normal(b - a);
            if (glm::dot(side, side) < 0.5 || glm::any(glm::lessThan(glm::max(a, b) + half, o)) ||
                glm::any(glm::greaterThan(glm::min(a, b) - half, mx))) continue;
            // Each neighbour uses the same cross-section at the bend, without overlapping quads.
            const auto joined = [&](P2 next) {
                const P2 sum = side + normal(next);
                return glm::dot(sum, sum) > 1e-8 ? glm::normalize(sum) : side;
            };
            const P2 first = k > 1 ? joined(a - t.pts[k - 2]) : side;
            const P2 last = k + 1 < t.pts.size() ? joined(t.pts[k + 1] - b) : side;
            const int steps = lod == 0 ? int(std::ceil(glm::length(b - a) / 8.0)) : 1;
            const auto section = [&](int j, int sign) {
                const double u = double(j) / steps;
                const P2 p = glm::mix(a, b, u), across = glm::mix(first, last, u);
                const double outer = lod == 0 ? half - 0.12 + 0.12 * noise::gradient(seed, p / 12.0 + double(sign)) : half;
                const double inner = 0.56 + 0.23 * noise::gradient(seed, p / 9.0 + P2(5.2 * sign, 7.3));
                return std::pair{p + across * (sign * outer) - o, p + across * (sign * inner) - o};
            };
            const auto draw = [&](std::vector<P2> local) {
                for (const auto& [e0, e1] : {std::pair{P2(0, 0), P2(0, 1)}, std::pair{P2(0, 1), P2(1, 1)},
                                             std::pair{P2(1, 1), P2(1, 0)}, std::pair{P2(1, 0), P2(0, 0)}})
                    if (local.size() >= 3) local = clip(local, e0 * grid::kCellSize, e1 * grid::kCellSize, -1.0);
                if (local.size() < 3) return;
                if (!tg) tg.emplace(plan.island(), o, lod);
                drape::polygon(out, *tg, local, lift, [&](P2 p, double y, glm::vec3 n) {
                    const P2 w = p + o;
                    const float tint = 0.88f + 0.25f * float(noise::gradient(seed, w / 22.0));
                    return Vertex{{float(p.x), float(y), float(p.y)}, n, glm::vec2(w), glm::vec3(tint),
                                  std::uint32_t(Material::DirtTrack), 0};
                });
            };
            for (int j = 0; j < steps; ++j) {
                const auto [left0, leftInner0] = section(j, -1);
                const auto [left1, leftInner1] = section(j + 1, -1);
                const auto [right0, rightInner0] = section(j, 1);
                const auto [right1, rightInner1] = section(j + 1, 1);
                if (lod == 0) {
                    draw({left0, left1, leftInner1, leftInner0});
                    draw({rightInner0, rightInner1, right1, right0});
                } else draw({left0, left1, right1, right0});
            }
        }
    }
}

}  // namespace gen
