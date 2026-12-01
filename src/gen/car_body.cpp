#include "gen/car_shape.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace gen::car_detail {

namespace {

constexpr float kHalfPi = std::numbers::pi_v<float> * 0.5f;

// What a strip of the section is: underside, body paint, the glasshouse's side, its roof edge,
// its roof (windscreen and back light run over the roof strip).
enum class Part { Under, Body, Side, RoofEdge, Roof };

struct Detail {
    int corner, shoulder, roofArc;  // segments in each rounded corner of the section
    float step;                     // m between sections
    bool arches;
};

// How far a corner of radius r rounds a side in at distance d from the end.
float rounding(float r, float d) {
    if (d >= r) return 0.0f;
    const float e = r - std::max(d, 0.0f);
    return r - std::sqrt(std::max(r * r - e * e, 0.0f));
}

float lerpAt(float z, float z0, float y0, float z1, float y1) {
    return y0 + (y1 - y0) * std::clamp((z - z0) / (z1 - z0), 0.0f, 1.0f);
}

struct Profile {
    float yb, yt, h, w, flare;  // underside, body top, glasshouse height, half width, flare
};

Profile profileAt(const Shape& s, float z, bool arches) {
    const float half = s.length * 0.5f, d = half - std::abs(z);
    Profile p{};
    p.yt = z > s.wsBase ? lerpAt(z, s.wsBase, s.belt, half, s.nose)
         : z < s.blBase ? lerpAt(z, s.blBase, s.belt, -half, s.tail) : s.belt;
    p.yt -= rounding(0.12f, d);
    p.yb = s.sill + 0.8f * rounding(0.12f, d);  // the bumpers tuck under
    p.w = s.width * 0.5f - rounding(s.endRound, d);
    if (arches)
        for (const float axle : {s.wheelbase * 0.5f, -s.wheelbase * 0.5f}) {
            const float dz = std::abs(z - axle), r = s.wheelR + 0.07f;
            if (dz < r) p.yb = std::max(p.yb, s.wheelR + std::sqrt(r * r - dz * dz));
            const float f = std::clamp(1.0f - dz / (r + 0.25f), 0.0f, 1.0f);
            p.flare = std::max(p.flare, 0.035f * f * f * (3.0f - 2.0f * f));
        }
    // The roof crowns a little; the windscreen and back light slope down to the belt.
    const auto roofAt = [&](float q) {
        const float mid = (s.roofFront + s.roofRear) * 0.5f, span = (s.roofFront - s.roofRear) * 0.5f;
        const float t = (q - mid) / span;
        return s.roof - 0.04f * t * t;
    };
    float yr = p.yt;
    if (z < s.wsBase && z > s.blBase)
        yr = z > s.roofFront ? lerpAt(z, s.roofFront, roofAt(s.roofFront), s.wsBase, s.belt)
           : z < s.roofRear  ? lerpAt(z, s.roofRear, roofAt(s.roofRear), s.blBase, s.belt)
                             : roofAt(z);
    p.h = std::max(yr - p.yt, 0.0f);
    return p;
}

// The right half of a section, from the bottom centre round to the roof centre; parts[i] is
// the strip from point i to i + 1. The same count of points everywhere (a collapsed
// glasshouse is a run of points on the bonnet).
void halfRing(const Shape& s, const Profile& p, const Detail& dl, std::vector<glm::vec2>& pts, std::vector<Part>& parts) {
    pts.clear(), parts.clear();
    const auto add = [&](glm::vec2 q, Part part) { pts.push_back(q), parts.push_back(part); };
    const float side = p.yt - p.yb;
    const float rc = std::min(0.1f, side * 0.35f), rs = std::min(0.08f, side * 0.3f);
    add({0.0f, p.yb}, Part::Under);
    add({p.w - rc, p.yb}, Part::Body);
    for (int i = 1; i <= dl.corner; ++i) {
        const float a = kHalfPi * float(i) / float(dl.corner);
        add({p.w - rc + rc * std::sin(a), p.yb + rc - rc * std::cos(a)}, Part::Body);
    }
    add({p.w + p.flare, p.yb + rc + (side - rc - rs) * 0.4f}, Part::Body);
    add({p.w, p.yt - rs}, Part::Body);
    for (int i = 1; i <= dl.shoulder; ++i) {
        const float a = kHalfPi * float(i) / float(dl.shoulder);
        add({p.w - rs + rs * std::cos(a), p.yt - rs + rs * std::sin(a)}, Part::Body);
    }
    const float wc = p.w - kInset, rr = std::min(0.14f, p.h * 0.5f);
    const float x = wc - s.tumble * std::clamp(p.h / 0.4f, 0.0f, 1.0f), top = p.yt + p.h;
    add({wc, p.yt}, Part::Side);
    add({x, top - rr}, Part::RoofEdge);
    for (int i = 1; i <= dl.roofArc; ++i) {
        const float a = kHalfPi * float(i) / float(dl.roofArc);
        add({x - rr + rr * std::cos(a), top - rr + rr * std::sin(a)}, i == dl.roofArc ? Part::Roof : Part::RoofEdge);
    }
    add({0.0f, top}, Part::Roof);
}

}  // namespace

DoorSpan doorSpan(const Shape& s) {
    const float bPillar = s.roofFront - 0.8f;
    const float back = bPillar > s.roofRear + 0.15f ? bPillar : s.roofRear - 0.1f;
    const float arch = s.wheelbase * 0.5f - (s.wheelR + 0.07f) - 0.25f;  // the front flare's end
    return {back, arch - back > 0.8f ? arch : s.wsBase - 0.1f};          // else over the arch (vans)
}

Section sectionAt(const Shape& s, float z) {
    const Profile p = profileAt(s, z, true);
    return {p.yb, p.yt, p.yt + p.h, p.w};
}

void loftBody(MeshBuilder& m, const Shape& s, int lod, Surface paint, Surface glass, const Lining* lining,
              const DoorSplit* doors) {
    const DoorSpan door = doorSpan(s);
    const Detail dl = lod == 0 ? Detail{1, 1, 2, 0.8f, true} : Detail{1, 1, 1, 2.0f, false};
    const float half = s.length * 0.5f;
    const float bPillar = s.roofFront - 0.8f;
    const bool hasB = bPillar > s.roofRear + 0.15f;
    const float sideFrom = !s.rearGlass && hasB ? bPillar + 0.05f : s.roofRear + 0.06f, sideTo = s.roofFront - 0.03f;

    // Sections: evenly spaced, plus every edge of glass, the ends' rounding and the arches.
    std::vector<float> zs;
    for (float z = -half; z < half; z += dl.step) zs.push_back(z);
    zs.push_back(half);
    for (const float z : {s.wsBase, s.roofFront, s.roofRear, s.blBase, (s.roofFront + s.roofRear) * 0.5f}) zs.push_back(z);
    if (lod == 0) {  // the glass's edges (far away the pillars fall where they may)
        for (const float z : {sideFrom, sideTo, s.roofFront + 0.03f, s.wsBase - 0.03f, s.blBase + 0.03f, s.roofRear - 0.03f})
            zs.push_back(z);
        if (hasB) zs.push_back(bPillar - 0.05f), zs.push_back(bPillar + 0.05f);
        zs.push_back(door.from), zs.push_back(door.to);
    }
    for (const float d : lod == 0 ? std::vector<float>{0.03f, 0.1f, 0.22f, s.endRound} : std::vector<float>{0.12f})
        zs.push_back(half - d), zs.push_back(d - half);
    if (dl.arches)
        for (const float axle : {s.wheelbase * 0.5f, -s.wheelbase * 0.5f}) {
            const float r = s.wheelR + 0.07f;
            for (int i = -3; i <= 3; ++i) zs.push_back(axle + r * std::sin(kHalfPi * float(i) / 3.0f));
            zs.push_back(axle - r - 0.25f), zs.push_back(axle + r + 0.25f);
        }
    std::erase_if(zs, [&](float z) { return std::abs(z) > half; });
    std::sort(zs.begin(), zs.end());
    zs.erase(std::unique(zs.begin(), zs.end(), [](float a, float b) { return b - a < 0.01f; }), zs.end());
    zs.back() = half;

    // The grid of full rings (right half, then the left mirrored back to the bottom).
    std::vector<glm::vec2> pts;
    std::vector<Part> parts;
    std::vector<std::vector<glm::vec3>> grid;
    std::vector<Part> ringParts;
    for (const float z : zs) {
        halfRing(s, profileAt(s, z, dl.arches), dl, pts, parts);
        const std::size_t n = pts.size();
        std::vector<glm::vec3> ring;
        for (std::size_t j = 0; j < n; ++j) ring.push_back({pts[j].x, pts[j].y, z});
        for (std::size_t k = n - 2; k >= 1; --k) ring.push_back({-pts[k].x, pts[k].y, z});
        grid.push_back(std::move(ring));
        if (ringParts.empty()) {
            ringParts.assign(parts.begin(), parts.end() - 1);
            for (std::size_t k = n - 1; k >= 1; --k) ringParts.push_back(parts[k - 1]);
        }
    }
    const std::size_t rn = grid[0].size(), sn = grid.size();

    // Smooth normals: area-weighted face normals summed at each grid point.
    std::vector<std::vector<glm::vec3>> normal(sn, std::vector<glm::vec3>(rn, glm::vec3(0.0f)));
    const auto corners = [&](std::size_t k, std::size_t j) {
        const std::size_t j1 = (j + 1) % rn;
        return std::array<std::pair<std::size_t, std::size_t>, 4>{{{k, j}, {k, j1}, {k + 1, j1}, {k + 1, j}}};
    };
    for (std::size_t k = 0; k + 1 < sn; ++k)
        for (std::size_t j = 0; j < rn; ++j) {
            const auto c = corners(k, j);
            for (const auto& t : {std::array<int, 3>{0, 1, 2}, std::array<int, 3>{0, 2, 3}}) {
                const glm::vec3 a = grid[c[t[0]].first][c[t[0]].second], b = grid[c[t[1]].first][c[t[1]].second],
                                d = grid[c[t[2]].first][c[t[2]].second];
                const glm::vec3 x = glm::cross(b - a, d - a);
                for (const int i : t) normal[c[i].first][c[i].second] += x;
            }
        }

    std::vector<Vertex>* out = &m.vertices();
    const auto emit = [&](glm::vec3 p, glm::vec3 n, glm::vec2 uv, const Surface& sf) {
        out->push_back({p, n, uv, sf.tint, std::uint32_t(sf.material), 0});
    };
    // Where strip (k, j) goes: a door's part, or the body.
    const auto target = [&](std::size_t k, std::size_t j, float zm) {
        const Part part = ringParts[j];
        if (!doors || lod != 0 || zm < door.from || zm > door.to || (part != Part::Body && part != Part::Side))
            return &m.vertices();
        const float x = grid[k][j].x + grid[k][(j + 1) % rn].x;
        return doors->out[x > 0.0f ? 0 : 1];
    };
    for (std::size_t k = 0; k + 1 < sn; ++k) {
        const float zm = (zs[k] + zs[k + 1]) * 0.5f;
        const bool sideGlass = zm > sideFrom && zm < sideTo && !(hasB && std::abs(zm - bPillar) < 0.05f);
        const bool topGlass = (zm > s.roofFront + 0.03f && zm < s.wsBase - 0.03f) || (zm > s.blBase + 0.03f && zm < s.roofRear - 0.03f);
        for (std::size_t j = 0; j < rn; ++j) {
            const Part part = ringParts[j];
            const Surface& sf = part == Part::Under                ? kRubber
                                : part == Part::Side && sideGlass  ? glass
                                : part == Part::Roof && topGlass   ? glass
                                                                   : paint;
            const auto c = corners(k, j);
            out = target(k, j, zm);
            for (const auto& t : {std::array<int, 3>{0, 1, 2}, std::array<int, 3>{0, 2, 3}}) {
                const glm::vec3 a = grid[c[t[0]].first][c[t[0]].second], b = grid[c[t[1]].first][c[t[1]].second],
                                d = grid[c[t[2]].first][c[t[2]].second];
                const glm::vec3 x = glm::cross(b - a, d - a);
                if (glm::length(x) < 1e-6f) continue;
                const glm::vec3 face = glm::normalize(x);
                for (const int i : t) {
                    const auto [gk, gj] = c[i];
                    const glm::vec3 sum = normal[gk][gj];
                    glm::vec3 n = glm::length(sum) > 1e-9f ? glm::normalize(sum) : face;
                    if (glm::dot(n, face) < 0.3f) n = face;  // a crease: keep it sharp
                    const glm::vec3 p = grid[gk][gj];
                    emit(p, n, {p.z, p.y + std::abs(p.x)}, sf);
                }
            }
        }
    }
    // The lining: every strip but the underside and the glass, again 3.5 cm inside, facing in.
    if (lining && lod == 0)
        for (std::size_t k = 0; k + 1 < sn; ++k) {
            const float zm = (zs[k] + zs[k + 1]) * 0.5f;
            if (zm < lining->from || zm > lining->to) continue;
            const bool sideGlass = zm > sideFrom && zm < sideTo && !(hasB && std::abs(zm - bPillar) < 0.05f);
            const bool topGlass = (zm > s.roofFront + 0.03f && zm < s.wsBase - 0.03f) || (zm > s.blBase + 0.03f && zm < s.roofRear - 0.03f);
            for (std::size_t j = 0; j < rn; ++j) {
                const Part part = ringParts[j];
                if (part == Part::Under || (part == Part::Side && sideGlass) || (part == Part::Roof && topGlass)) continue;
                const Surface& sf = part == Part::Body ? lining->door : lining->head;
                const auto c = corners(k, j);
                out = target(k, j, zm);
                const auto inner = [&](int i) {
                    const auto [gk, gj] = c[i];
                    const glm::vec3 sum = normal[gk][gj];
                    const glm::vec3 n = glm::length(sum) > 1e-9f ? glm::normalize(sum) : glm::vec3(0.0f);
                    return std::pair{grid[gk][gj] - n * 0.035f, -n};
                };
                for (const auto& t : {std::array<int, 3>{0, 2, 1}, std::array<int, 3>{0, 3, 2}}) {
                    const auto [a, na] = inner(t[0]);
                    const auto [b, nb] = inner(t[1]);
                    const auto [d, nd] = inner(t[2]);
                    const glm::vec3 x = glm::cross(b - a, d - a);
                    if (glm::length(x) < 1e-6f) continue;
                    const glm::vec3 face = glm::normalize(x);
                    for (const auto& [p, n] : {std::pair{a, na}, std::pair{b, nb}, std::pair{d, nd}})
                        emit(p, glm::dot(n, face) < 0.3f ? face : n, {p.z, p.y + std::abs(p.x)}, sf);
                }
            }
        }
    out = &m.vertices();
    // Flat end caps, fanned from the middle.
    for (const std::size_t k : {std::size_t(0), sn - 1}) {
        const glm::vec3 out(0.0f, 0.0f, k == 0 ? -1.0f : 1.0f);
        glm::vec3 c(0.0f);
        for (const glm::vec3& p : grid[k]) c += p / float(rn);
        for (std::size_t j = 0; j < rn; ++j) {
            glm::vec3 a = grid[k][j], b = grid[k][(j + 1) % rn];
            if (k == 0) std::swap(a, b);
            if (glm::length(glm::cross(a - c, b - c)) < 1e-6f) continue;
            const Surface& sf = ringParts[j] == Part::Under ? kRubber : paint;
            for (const glm::vec3& p : {c, a, b}) emit(p, out, {p.x, p.y}, sf);
        }
    }
}

}  // namespace gen::car_detail
