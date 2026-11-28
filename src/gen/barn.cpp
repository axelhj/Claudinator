// Barn-house: one tall volume with its gable end to the street; sliding double doors with
// trim borders and X braces, a loft door under a hay hood, gambrel or gable roof, a few small
// four-pane windows, corner boards, optional cupola on the ridge.
#include "gen/building.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace gen {
namespace {

constexpr float kOverhang = 0.35f;
constexpr float kKnee = 0.55f;        // gambrel knee, fraction of the half span from the ridge
constexpr float kLowerSlope = 1.8f;   // gambrel rise per run, lower (steep) part
constexpr float kUpperSlope = 0.55f;  // ... upper (shallow) part

constexpr std::array<glm::vec3, 5> kWalls{{{0.55f, 0.14f, 0.11f}, {0.92f, 0.91f, 0.88f},
                                           {0.55f, 0.53f, 0.5f}, {0.25f, 0.22f, 0.2f},
                                           {0.55f, 0.62f, 0.52f}}};
constexpr std::array<glm::vec3, 4> kRoofTints{{{0.28f, 0.4f, 0.33f}, {0.32f, 0.32f, 0.34f},
                                               {0.4f, 0.14f, 0.12f}, {0.15f, 0.15f, 0.17f}}};

// Quad wound so its normal points along `dir`.
void orientedQuad(MeshBuilder& m, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d,
                  glm::vec2 ta, glm::vec2 tb, glm::vec2 tc, glm::vec2 td, glm::vec3 dir) {
    if (glm::dot(glm::cross(b - a, c - a), dir) >= 0.0f) m.quad(a, b, c, d, ta, tb, tc, td);
    else m.quad(a, d, c, b, ta, td, tc, tb);
}

// Height of the roof above the eave line at distance s from the ridge (half span hw).
float roofRise(const BarnParams& p, float hw, float s) {
    const float run = hw + kOverhang;
    if (!p.gambrel) return hw * p.pitch * (1.0f - s / run);
    const float k = hw * kKnee, r1 = (run - k) * kLowerSlope;
    return s <= k ? r1 + (k - s) * kUpperSlope : (run - s) * kLowerSlope;
}

// Closed gambrel solid: four slopes, two pentagon ends (in `gable`), soffit.
void gambrelRoof(MeshBuilder& m, const BarnParams& p, glm::vec3 c, glm::vec3 along, glm::vec3 across,
                 float halfLen, float hw, const Surface& gable) {
    const glm::vec3 up{0, 1, 0};
    const float run = hw + kOverhang, k = hw * kKnee;
    const glm::vec2 prof[5] = {{-run, 0}, {-k, roofRise(p, hw, k)}, {0, roofRise(p, hw, 0)},
                               {k, roofRise(p, hw, k)}, {run, 0}};
    auto P = [&](float a, glm::vec2 q) { return c + along * a + across * q.x + up * q.y; };
    float slope = 0.0f;
    for (int i = 0; i < 4; ++i) {
        const float len = glm::length(prof[i + 1] - prof[i]);
        const glm::vec3 dir = up + across * (prof[i].x + prof[i + 1].x < 0.0f ? -1.0f : 1.0f);
        orientedQuad(m, P(-halfLen, prof[i]), P(halfLen, prof[i]), P(halfLen, prof[i + 1]),
                     P(-halfLen, prof[i + 1]), {0, slope}, {2 * halfLen, slope},
                     {2 * halfLen, slope + len}, {0, slope + len}, dir);
        slope += len;
    }
    orientedQuad(m, P(-halfLen, prof[0]), P(halfLen, prof[0]), P(halfLen, prof[4]),
                 P(-halfLen, prof[4]), {0, 0}, {2 * halfLen, 0}, {2 * halfLen, 2 * run},
                 {0, 2 * run}, -up);
    const Surface roof = m.surface;
    m.surface = gable;
    for (const float a : {-halfLen, halfLen}) {
        const glm::vec3 dir = along * a;
        for (int i = 1; i < 4; ++i) {
            glm::vec3 t0 = P(a, prof[0]), t1 = P(a, prof[i]), t2 = P(a, prof[i + 1]);
            glm::vec2 u0 = prof[0], u1 = prof[i], u2 = prof[i + 1];
            if (glm::dot(glm::cross(t1 - t0, t2 - t0), dir) < 0.0f) std::swap(t1, t2), std::swap(u1, u2);
            m.tri(t0, t1, t2, u0, u1, u2);
        }
    }
    m.surface = roof;
}

// A board door panel on the wall face: trim border and an X brace.
void bracedPanel(MeshBuilder& m, const Frame& f, Rect r, const Surface& wall, const Surface& trim) {
    m.surface = wall;
    m.block(f, r, 0.0f, 0.08f);
    m.surface = trim;
    const float b = 0.14f, z0 = 0.08f, z1 = 0.11f;
    m.block(f, {r.min, {r.min.x + b, r.max.y}}, z0, z1);
    m.block(f, {{r.max.x - b, r.min.y}, r.max}, z0, z1);
    m.block(f, {{r.min.x + b, r.min.y}, {r.max.x - b, r.min.y + b}}, z0, z1);
    m.block(f, {{r.min.x + b, r.max.y - b}, {r.max.x - b, r.max.y}}, z0, z1);
    const Rect in = r.inset(b);
    for (const bool rising : {true, false}) {
        const glm::vec2 p0 = rising ? in.min : glm::vec2(in.min.x, in.max.y);
        const glm::vec2 p1 = rising ? in.max : glm::vec2(in.max.x, in.min.y);
        const glm::vec2 d = p1 - p0;
        Frame g;
        g.origin = f.at(p0.x, p0.y, 0.0f);
        g.right = glm::normalize(f.right * d.x + f.up * d.y);
        g.out = f.out;
        g.up = glm::cross(g.out, g.right);
        m.block(g, {{0, -b * 0.4f}, {glm::length(d), b * 0.4f}}, z0, rising ? z1 : z1 - 0.005f);
    }
}

}  // namespace

BarnParams randomBarn(Rng& r, Footprint lot, int front, std::uint64_t seed) {
    BarnParams p;
    p.seed = seed;
    p.front = front;
    const float lotDepth = front == 0 || front == 2 ? lot.size().y : lot.size().x;
    const float width = r.uniform(9.0f, 13.0f), depth = std::min(r.uniform(12.0f, 19.0f), lotDepth - 3.0f);
    p.box = frontBox(lot, front, width, depth, r.uniform(1.5f, lotDepth - depth - 1.0f));
    p.eave = r.uniform(4.2f, 6.0f);
    p.gambrel = r.chance(0.6f);
    p.pitch = r.uniform(0.75f, 1.1f);
    const glm::vec3 wall = r.chance(0.5f) ? kWalls[0] : r.pick(kWalls);  // mostly barn red
    p.wall = {Material::Clapboard, wall};
    const bool light = wall.r > 0.8f;
    p.trim = {Material::TrimPaint, light ? glm::vec3(0.2f, 0.2f, 0.2f) : glm::vec3(0.93f)};
    p.roof = r.chance(0.7f) ? Surface{Material::StandingSeam, r.pick(kRoofTints)}
                            : Surface{Material::Shingles};
    p.sideWindows = r.range(1, 4);
    p.cupola = r.chance(0.4f);
    return p;
}

void generateBarn(MeshBuilder& m, const BarnParams& p, int lod) {
    const Footprint& b = p.box;
    const glm::vec2 c = b.centre(), size = b.size();
    const bool frontAlongX = p.front == 0 || p.front == 2;
    const float hw = (frontAlongX ? size.x : size.y) * 0.5f;  // across the ridge
    const float halfLen = (frontAlongX ? size.y : size.x) * 0.5f;

    m.surface = {Material::Concrete, {0.65f, 0.64f, 0.6f}};  // foundation
    m.box({c.x, 0.15f, c.y}, {size.x * 0.5f + 0.04f, 0.15f, size.y * 0.5f + 0.04f}, kNoBottom);

    // Walls: small four-pane windows, sparse.
    WindowSpec win = defaultWindow(WindowKind::Casement);
    win.width = 0.9f, win.height = 0.9f, win.sill = 0.4f, win.cols = 2, win.rows = 2;
    win.frameSurface = p.trim;
    win.trimSurface = p.trim;
    win.sillTrim = true;
    const auto walls = footprintWalls(b.min, b.max, 0.0f);
    const float doorW = std::min(4.2f, hw * 0.8f), doorH = std::min(p.eave - 0.8f, 3.8f);
    for (int i = 0; i < 4; ++i) {
        const int face = (i - p.front + 4) % 4;
        const Wall& w = walls[std::size_t(i)];
        std::vector<float> xs;
        if (face == 1 || face == 3)
            for (int k = 0; k < p.sideWindows; ++k) xs.push_back(w.width * (float(k) + 0.5f) / float(p.sideWindows));
        else if (face == 2) xs.push_back(w.width * 0.5f);
        else if (w.width * 0.5f - doorW - 2.0f > 0.8f)
            xs = {w.width * 0.5f - doorW - 1.2f, w.width * 0.5f + doorW + 1.2f};
        std::vector<Opening> openings;
        for (const float x : xs)
            if (lod < 2)
                openings.push_back({{{x - 0.7f, 1.3f}, {x + 0.7f, 2.9f}}, win,
                                    windowId(rng::hash(p.seed, face, int(x * 10.0f)), Glass::Home)});
        wallWithOpenings(m, w, p.eave, openings, p.wall, lod);
        if (lod == 0) {  // corner boards
            m.surface = p.trim;
            m.block(w.frame, {{0, 0}, {0.18f, p.eave}}, 0.0f, 0.03f, kFront | kRight);
            m.block(w.frame, {{w.width - 0.18f, 0}, {w.width, p.eave}}, 0.0f, 0.03f, kFront | kLeft);
        }
    }

    // Roof: the ridge runs away from the street.
    m.surface = p.roof;
    if (p.gambrel) {
        const glm::vec3 along = frontAlongX ? glm::vec3(0, 0, 1) : glm::vec3(1, 0, 0);
        const glm::vec3 across = frontAlongX ? glm::vec3(1, 0, 0) : glm::vec3(0, 0, 1);
        gambrelRoof(m, p, {c.x, p.eave, c.y}, along, across, halfLen, hw, p.wall);
    } else {
        if (lod == 0) m.roofTrim = p.trim;
        m.gableRoof(b.min, b.max, p.eave, hw * p.pitch, !frontAlongX, kOverhang, &p.wall);
        m.roofTrim.reset();
    }

    // Sliding doors on the gable end, loft door and hay hood above.
    const Wall& fw = walls[std::size_t(p.front)];
    const Frame& f = fw.frame;
    const float mid = fw.width * 0.5f;
    if (lod == 2) {
        m.surface = {Material::Clapboard, p.wall.tint * 0.7f};
        m.face(f, {{mid - doorW * 0.5f, 0.05f}, {mid + doorW * 0.5f, doorH}}, 0.05f);
        return;
    }
    bracedPanel(m, f, {{mid - doorW * 0.5f, 0.05f}, {mid, doorH}}, p.wall, p.trim);
    bracedPanel(m, f, {{mid, 0.05f}, {mid + doorW * 0.5f, doorH}}, p.wall, p.trim);
    m.surface = {Material::Aluminum, {0.25f, 0.25f, 0.27f}};  // track
    m.block(f, {{mid - doorW - 0.2f, doorH + 0.05f}, {mid + doorW + 0.2f, doorH + 0.2f}}, 0.0f, 0.15f);
    if (roofRise(p, hw, 0.95f) > 2.6f) {
        const float y = p.eave + 0.3f;
        bracedPanel(m, f, {{mid - 0.75f, y}, {mid + 0.75f, y + 1.7f}}, p.wall, p.trim);
        m.surface = p.roof;
        m.block(f, {{mid - 0.95f, y + 1.8f}, {mid + 0.95f, y + 2.0f}}, 0.0f, 0.8f);
    }
    if (p.cupola) {  // louvred box with a pyramid cap on the ridge
        const float top = p.eave + roofRise(p, hw, 0.0f), s = 0.8f;
        m.surface = p.wall;
        m.box({c.x, top + 0.5f, c.y}, {s, 0.9f, s}, kNoBottom);
        m.surface = p.trim;
        m.trimBand(c - s, c + s, top + 1.3f, top + 1.45f, 0.08f);
        m.surface = p.roof;
        m.hipRoof(c - s - 0.1f, c + s + 0.1f, top + 1.45f, 1.0f);
    }
}

}  // namespace gen
