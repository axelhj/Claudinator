// Victorian house: foundation, 2-3 storeys of tall sash windows with trim, bay windows and a
// door on the front, porch (posts, rails with balusters, lean-to roof), steep shingle roof with dormers or an attic
// window, chimney, optional corner turret with a conical roof. Pastel siding, contrasting trim.
#include "gen/building.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>
#include <vector>

namespace gen {
namespace {

constexpr float kFoundation = 0.5f;
constexpr float kOverhang = 0.4f;
constexpr float kTurretR = 1.8f;
constexpr float kPi = 3.14159265f;

constexpr std::array<glm::vec3, 8> kPastels{{{0.95f, 0.78f, 0.76f}, {0.74f, 0.85f, 0.95f},
                                             {0.96f, 0.91f, 0.68f}, {0.76f, 0.91f, 0.78f},
                                             {0.88f, 0.8f, 0.94f}, {0.97f, 0.95f, 0.9f},
                                             {0.6f, 0.72f, 0.66f}, {0.95f, 0.85f, 0.7f}}};
constexpr std::array<glm::vec3, 5> kTrims{{{0.95f, 0.95f, 0.92f}, {0.95f, 0.92f, 0.8f},
                                           {0.35f, 0.18f, 0.25f}, {0.2f, 0.32f, 0.3f},
                                           {0.55f, 0.25f, 0.2f}}};
constexpr std::array<glm::vec3, 4> kRoofs{{{1.0f, 1.0f, 1.0f}, {0.7f, 0.8f, 1.1f},
                                           {1.3f, 0.85f, 0.75f}, {0.8f, 1.1f, 0.85f}}};

int segments(int lod) { return lod == 0 ? 16 : lod == 1 ? 10 : 6; }

// Glass quad on a cylinder wall facing `d`, uv 0..1 (window.glsl), with a trim surround.
void turretWindow(MeshBuilder& m, glm::vec3 c, glm::vec3 d, float r, float y0, float w, float h,
                  const Surface& trim, std::uint32_t id, int lod) {
    const glm::vec3 t{d.z, 0.0f, -d.x}, up{0, 1, 0};
    auto at = [&](float x, float y, float out) { return c + d * (r + out) + t * x + up * y; };
    if (lod == 0) {
        m.surface = trim;
        const float e = 0.12f;
        m.quad(at(-w * 0.5f - e, y0 - e, 0.01f), at(w * 0.5f + e, y0 - e, 0.01f),
               at(w * 0.5f + e, y0 + h + e, 0.01f), at(-w * 0.5f - e, y0 + h + e, 0.01f), {0, 0},
               {w + 2 * e, 0}, {w + 2 * e, h + 2 * e}, {0, h + 2 * e});
    }
    m.surface = {Material::Glass};
    m.windowId = id;
    m.quad(at(-w * 0.5f, y0, 0.02f), at(w * 0.5f, y0, 0.02f), at(w * 0.5f, y0 + h, 0.02f),
           at(-w * 0.5f, y0 + h, 0.02f), {0, 0}, {1, 0}, {1, 1}, {0, 1});
    m.windowId = 0;
}

}  // namespace

VictorianParams randomVictorian(Rng& r, Footprint lot, int front, std::uint64_t seed) {
    VictorianParams p;
    p.seed = seed;
    p.front = front;
    p.porch = r.chance(0.8f);
    p.porchDepth = r.uniform(2.0f, 2.6f);
    // Mostly 2-3 windows across (bays of 2.5-3 m); a wide 4-window house now and then.
    const float lotWidth = front == 0 || front == 2 ? lot.size().x : lot.size().y;
    const float width = std::min(r.chance(0.1f) ? r.uniform(11.0f, 12.5f) : r.uniform(6.8f, 9.8f), std::max(lotWidth - 1.2f, 6.0f));
    const float depth = r.uniform(8.5f, 12.0f);
    const float lotDepth = front == 0 || front == 2 ? lot.size().y : lot.size().x;
    const float room = std::max(0.0f, lotDepth - depth - p.porchDepth - 9.0f);  // keep a back yard
    p.box = frontBox(lot, front, width, depth, p.porchDepth + 1.4f + r.uniform(0.0f, std::min(room, 7.0f)));

    const Surface trim{Material::TrimPaint, r.pick(kTrims)};
    FacadeSpec& f = p.facade;
    f.seed = seed;
    const float storeys = r.uniform();
    f.floors = storeys < 0.25f ? 1 : storeys < 0.8f ? 2 : 3;
    f.groundHeight = 3.4f;
    f.floorHeight = 3.1f;
    f.bay = r.uniform(2.5f, 3.0f);
    f.corner = 0.25f;
    f.wall = r.chance(0.8f) ? Surface{Material::Clapboard, r.pick(kPastels)}
                            : Surface{Material::Brick, {0.85f, 0.75f, 0.7f}};
    f.groundWall = f.wall;
    f.a = randomWindow(r, WindowKind::Sash);
    f.a.trimSurface = trim;
    f.a.lintel = f.a.sillTrim = true;
    f.b = randomWindow(r, WindowKind::Bay);
    f.b.frameSurface = f.a.frameSurface;
    f.b.trimSurface = trim;
    const float bayRoll = r.uniform();
    f.rhythm = bayRoll < 0.3f ? 0u : 1u;  // bay window in bay 0 (or none)
    f.rhythmLength = 16;
    f.symmetric = bayRoll > 0.75f && width > 9.0f;  // twin bays
    f.door = true;
    f.doorSpec = defaultDoor();
    f.doorSpec.trimSurface = trim;
    f.doorSpec.frameSurface = {Material::TrimPaint, r.pick(kTrims) * 0.8f};
    f.topOwn = f.floors == 3;
    f.top = f.a;
    f.top.height = 1.2f;
    f.top.shutters = false;

    const float u = r.uniform();
    p.roof = u < 0.45f ? VictorianRoof::FrontGable : u < 0.75f ? VictorianRoof::SideGable
                                                    : VictorianRoof::Hip;
    p.pitch = r.uniform(0.8f, 1.2f);
    p.roofSurface = {Material::Shingles, r.pick(kRoofs)};
    p.dormers = p.roof == VictorianRoof::FrontGable ? 0 : r.range(0, 2);
    p.turret = f.floors >= 2 && width > 8.5f && r.chance(0.2f);
    p.turretCorner = r.range(0, 1);
    return p;
}

namespace {

// Quad a-b-c-d turned to face `facing`.
void quadFacing(MeshBuilder& m, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec2 ta, glm::vec2 tb,
                glm::vec2 tc, glm::vec2 td, glm::vec3 facing) {
    if (glm::dot(glm::cross(b - a, c - a), facing) >= 0.0f) m.quad(a, b, c, d, ta, tb, tc, td);
    else m.quad(a, d, c, b, ta, td, tc, tb);
}

// Where the porch's parts go, in the front wall's frame (x along the wall, y up from the pad,
// z out): the deck, the steps centred on the door, and the posts (the corners, either side of
// the steps, and evenly between where spans run long). ok is false without room for a porch.
struct PorchLayout {
    Frame pf;
    float x0 = 0, x1 = 0, d = 0, deckY = 0, roofY = 0, xd = 0, s0 = 0, s1 = 0;
    int risers = 2;
    std::vector<float> xs;  // post centres
    float pz0 = 0, pz1 = 0, pzc = 0, t1 = 0;  // posts' z span and centre; the top rail's top
    bool ok = false;
    bool opening(float a, float e) const { return a < xd && e > xd; }  // the span at the steps
    float step(int k) const { return deckY * float(risers - k) / float(risers); }  // riser k's top
};

PorchLayout porchLayout(const VictorianParams& p) {
    const FacadeSpec& f = p.facade;
    const Wall fw = footprintWalls(p.box.min, p.box.max, 0.0f)[std::size_t(p.front)];
    PorchLayout q;
    q.pf = fw.frame;
    const float W = fw.width;
    const float cw = std::min(f.corner, W * 0.25f);
    const Repeat rep = repeatAlong(W - 2.0f * cw, f.bay);
    q.xd = cw + rep.step * (float(rep.count / 2) + 0.5f);
    float lo = f.rhythm ? cw + rep.step : 0.3f, hi = f.symmetric && f.rhythm ? W - cw - rep.step : W - 0.3f;
    if (p.turret && p.turretCorner == 0) lo = std::max(lo, kTurretR * 1.7f);
    if (p.turret && p.turretCorner == 1) hi = std::min(hi, W - kTurretR * 1.7f);
    q.x0 = std::max(lo, q.xd - 2.8f), q.x1 = std::min(hi, q.xd + 2.8f), q.d = p.porchDepth;
    if (q.x1 - q.x0 < 2.0f) return q;  // a narrow front with a bay or turret: no room for a porch
    q.ok = true;
    q.deckY = kFoundation + f.doorSpec.sill;
    q.roofY = kFoundation + f.groundHeight - 0.25f;
    q.s0 = std::max(q.x0, q.xd - 0.8f), q.s1 = std::min(q.x1, q.xd + 0.8f);
    q.risers = std::max(2, int(std::lround(q.deckY / 0.18f)));
    std::vector<float>& xs = q.xs;
    xs = {q.x0 + 0.1f, q.x1 - 0.1f};
    if (q.s0 - q.x0 > 0.7f) xs.push_back(q.s0 - 0.1f);
    if (q.x1 - q.s1 > 0.7f) xs.push_back(q.s1 + 0.1f);
    std::sort(xs.begin(), xs.end());
    for (std::size_t i = 0, n0 = xs.size(); i + 1 < n0; ++i) {
        const float a = xs[i], e = xs[i + 1];
        if (e - a <= 2.6f || q.opening(a, e)) continue;
        const int n = int(std::ceil((e - a) / 2.4f));
        for (int k = 1; k < n; ++k) xs.push_back(a + (e - a) * float(k) / float(n));
    }
    std::sort(xs.begin(), xs.end());
    q.pz0 = q.d - 0.26f, q.pz1 = q.d - 0.08f, q.pzc = (q.pz0 + q.pz1) * 0.5f;
    q.t1 = q.deckY + 0.92f;
    return q;
}

// The porch on the door bay, clear of bay windows and the turret: a deck flush with the door's
// threshold, steps to the door, posts, rails with balusters along the front and both sides, a
// beam on the posts and a shingled lean-to roof against the wall, under the main eaves.
void addPorch(MeshBuilder& m, const VictorianParams& p, float top, int lod) {
    const PorchLayout q = porchLayout(p);
    if (!q.ok) return;
    const Surface trim = p.facade.a.trimSurface;
    const Frame& pf = q.pf;
    const float x0 = q.x0, x1 = q.x1, d = q.d, deckY = q.deckY, roofY = q.roofY;
    const float s0 = q.s0, s1 = q.s1;

    m.surface = {Material::TrimPaint, {0.5f, 0.48f, 0.45f}};  // deck and steps
    m.block(pf, {{x0, 0}, {x1, deckY}}, 0.0f, d, kNoBack);
    for (int k = 1; k < q.risers; ++k)
        m.block(pf, {{s0, 0}, {s1, q.step(k)}}, d + 0.3f * float(k - 1), d + 0.3f * float(k), kNoBack);
    m.surface = trim;
    m.block(pf, {{x0 - 0.02f, deckY - 0.16f}, {x1 + 0.02f, deckY}}, d, d + 0.03f, kNoBack);  // fascia

    // Roof: a beam on the posts, a ceiling, the lean-to slope and its ends.
    const float rx0 = x0 - 0.15f, rx1 = x1 + 0.15f, rz = d + 0.3f;
    const float back = std::min(roofY + 0.6f, top - 0.05f), front = std::min(roofY + 0.12f, back);
    m.block(pf, {{x0 - 0.05f, roofY - 0.2f}, {x1 + 0.05f, roofY}}, d - 0.3f, d - 0.04f, kNoBack);
    const glm::vec3 up = pf.up, out = pf.out, right = pf.right;
    quadFacing(m, pf.at(rx0, roofY, 0), pf.at(rx1, roofY, 0), pf.at(rx1, roofY, rz), pf.at(rx0, roofY, rz),
               {rx0, 0}, {rx1, 0}, {rx1, rz}, {rx0, rz}, -up);
    quadFacing(m, pf.at(rx0, front, rz), pf.at(rx1, front, rz), pf.at(rx1, roofY, rz), pf.at(rx0, roofY, rz),
               {rx0, front}, {rx1, front}, {rx1, roofY}, {rx0, roofY}, out);
    for (const float x : {rx0, rx1})
        quadFacing(m, pf.at(x, roofY, 0), pf.at(x, roofY, rz), pf.at(x, front, rz), pf.at(x, back, 0),
                   {0, roofY}, {rz, roofY}, {rz, front}, {0, back}, x == rx0 ? -right : right);
    m.surface = p.roofSurface;
    const float slope = std::sqrt(rz * rz + (back - front) * (back - front));
    quadFacing(m, pf.at(rx0, back, 0), pf.at(rx1, back, 0), pf.at(rx1, front, rz), pf.at(rx0, front, rz),
               {rx0, slope}, {rx1, slope}, {rx1, 0}, {rx0, 0}, up + out);
    if (lod == 2) return;

    const std::vector<float>& xs = q.xs;
    m.surface = trim;
    const float pz0 = q.pz0, pz1 = q.pz1, pzc = q.pzc;
    for (const float x : xs) {
        m.block(pf, {{x - 0.08f, deckY}, {x + 0.08f, roofY - 0.2f}}, pz0 + 0.01f, pz1 - 0.01f, kNoBack);
        if (lod == 0) {  // base and cap
            m.block(pf, {{x - 0.11f, deckY}, {x + 0.11f, deckY + 0.22f}}, pz0 - 0.02f, pz1 + 0.02f, kNoBack);
            m.block(pf, {{x - 0.11f, roofY - 0.36f}, {x + 0.11f, roofY - 0.2f}}, pz0 - 0.02f, pz1 + 0.02f, kNoBack);
        }
    }
    // Paired timber braces connect the posts to the header, above head height.
    if (lod == 0 && roofY - deckY > 2.75f) {
        for (std::size_t i = 0; i + 1 < xs.size(); ++i) {
            if (xs[i + 1] - xs[i] < 0.9f) continue;
            for (float side : {1.0f, -1.0f}) {
                const float x = side > 0.0f ? xs[i] : xs[i + 1];
                m.beam(pf.at(x + side * 0.05f, roofY - 0.58f, pzc - 0.04f),
                       pf.at(x + side * 0.43f, roofY - 0.23f, pzc - 0.04f),
                       (up - side * right) * 0.075f, out * 0.08f);
            }
        }
    }
    // Rails: a top and a bottom rail with balusters between (LOD 0; LOD 1 only the top rail),
    // along the front between posts but the steps' opening, and down both sides to the wall.
    const float r0 = deckY + 0.08f, r1 = deckY + 0.14f, t0 = deckY + 0.84f, t1 = q.t1;
    const auto rail = [&](glm::vec2 a, glm::vec2 e) {  // (x, z) to (x, z), along x or along z
        const auto bar = [&](float w, float y0, float y1) {
            const glm::vec2 lo2 = glm::min(a, e) - w, hi2 = glm::max(a, e) + w;
            m.block(pf, {{lo2.x, y0}, {hi2.x, y1}}, lo2.y, hi2.y, kAllFaces);
        };
        bar(0.05f, t0, t1);
        if (lod != 0) return;
        bar(0.035f, r0, r1);
        const int n = std::max(1, int(glm::length(e - a) / 0.14f));
        for (int k = 0; k < n; ++k) {
            const glm::vec2 b = glm::mix(a, e, (float(k) + 0.5f) / float(n));
            m.block(pf, {{b.x - 0.022f, r1}, {b.x + 0.022f, t0}}, b.y - 0.022f, b.y + 0.022f, kNoBack | kBack);
        }
    };
    for (std::size_t i = 0; i + 1 < xs.size(); ++i)
        if (!q.opening(xs[i], xs[i + 1])) rail({xs[i] + 0.08f, pzc}, {xs[i + 1] - 0.08f, pzc});
    for (const float x : {xs.front(), xs.back()}) rail({x, 0.08f}, {x, pz0 - 0.03f});
}

}  // namespace

Footprint victorianFootprint(const VictorianParams& p) {
    Footprint f = p.box;
    if (p.porch) {  // the porch stands in front of the box
        const float d = p.porchDepth;
        switch (p.front) {
            case 0: f.max.y += d; break;
            case 1: f.max.x += d; break;
            case 2: f.min.y -= d; break;
            default: f.min.x -= d; break;
        }
    }
    if (p.turret) {  // as generate places it
        const Wall fw = footprintWalls(p.box.min, p.box.max, 0.0f)[std::size_t(p.front)];
        const float side = p.turretCorner == 0 ? -1.0f : 1.0f;
        const glm::vec3 corner = fw.frame.at(p.turretCorner == 0 ? 0.0f : fw.width, 0, 0);
        const glm::vec3 tc = corner + glm::normalize(fw.frame.out + side * fw.frame.right) * (kTurretR * 0.55f);
        f.min = glm::min(f.min, glm::vec2(tc.x, tc.z) - kTurretR);
        f.max = glm::max(f.max, glm::vec2(tc.x, tc.z) + kTurretR);
    }
    return f;
}

std::vector<LocalBox> porchBoxes(const VictorianParams& p) {
    if (!p.porch) return {};
    const PorchLayout q = porchLayout(p);
    if (!q.ok) return {};
    std::vector<LocalBox> out;
    const auto add = [&](float xa, float xb, float ya, float yb, float za, float zb) {
        const glm::vec3 a = q.pf.at(xa, ya, za), b = q.pf.at(xb, yb, zb);
        out.push_back({glm::min(a, b), glm::max(a, b)});
    };
    add(q.x0, q.x1, 0.0f, q.deckY, 0.0f, q.d);
    for (int k = 1; k < q.risers; ++k)
        add(q.s0, q.s1, 0.0f, q.step(k), q.d + 0.3f * float(k - 1), q.d + 0.3f * float(k));
    for (const float x : q.xs) add(x - 0.11f, x + 0.11f, q.deckY, q.roofY - 0.2f, q.pz0 - 0.02f, q.pz1 + 0.02f);
    for (std::size_t i = 0; i + 1 < q.xs.size(); ++i)  // rails, balusters and all
        if (!q.opening(q.xs[i], q.xs[i + 1]))
            add(q.xs[i] + 0.08f, q.xs[i + 1] - 0.08f, q.deckY, q.t1, q.pzc - 0.05f, q.pzc + 0.05f);
    for (const float x : {q.xs.front(), q.xs.back()})
        add(x - 0.05f, x + 0.05f, q.deckY, q.t1, 0.03f, q.pz0 - 0.03f);
    return out;
}

void generateVictorian(MeshBuilder& m, const VictorianParams& p, int lod) {
    const Footprint& b = p.box;
    const FacadeSpec& f = p.facade;
    const float H = facadeHeight(f), top = kFoundation + H;
    const glm::vec2 c = b.centre(), size = b.size();
    const Surface trim = f.a.trimSurface;

    m.surface = {Material::Concrete, {0.7f, 0.68f, 0.64f}};  // foundation
    m.box({c.x, kFoundation * 0.5f, c.y}, {size.x * 0.5f + 0.05f, kFoundation * 0.5f, size.y * 0.5f + 0.05f},
          kNoBottom);
    FacadeSpec side = f;
    side.rhythm = 0;
    const auto walls = footprintWalls(b.min, b.max, kFoundation);
    for (int i = 0; i < 4; ++i) {
        const int face = (i - p.front + 4) % 4;
        buildFacade(m, walls[std::size_t(i)], face == 0 ? f : side, face, lod);
        if (lod == 0) {  // corner boards
            const Wall& w = walls[std::size_t(i)];
            m.surface = trim;
            m.block(w.frame, {{0, 0}, {0.16f, H}}, 0.0f, 0.03f, kFront | kRight);
            m.block(w.frame, {{w.width - 0.16f, 0}, {w.width, H}}, 0.0f, 0.03f, kFront | kLeft);
        }
    }

    // Roof. Front walls run along x for fronts 0 and 2.
    const bool frontAlongX = p.front == 0 || p.front == 2;
    const float depthHalf = (frontAlongX ? size.y : size.x) * 0.5f;
    const float widthHalf = (frontAlongX ? size.x : size.y) * 0.5f;
    float run = 0.0f, rise = 0.0f;  // of the front slope / the front gable
    m.surface = p.roofSurface;
    if (lod == 0) m.roofTrim = trim;
    switch (p.roof) {
        case VictorianRoof::SideGable:
            run = depthHalf + kOverhang, rise = depthHalf * p.pitch;
            m.gableRoof(b.min, b.max, top, rise, frontAlongX, kOverhang, &f.wall);
            break;
        case VictorianRoof::FrontGable:
            run = widthHalf + kOverhang, rise = widthHalf * p.pitch;
            m.gableRoof(b.min, b.max, top, rise, !frontAlongX, kOverhang, &f.wall);
            break;
        case VictorianRoof::Hip:
            run = std::min(depthHalf, widthHalf) + kOverhang, rise = (run - kOverhang) * p.pitch;
            m.hipRoof(b.min, b.max, top, rise, kOverhang);
            break;
    }
    m.roofTrim.reset();
    // Chimney through the roof near one end.
    const glm::vec2 along = frontAlongX ? glm::vec2(1, 0) : glm::vec2(0, 1);
    const glm::vec2 cc = c + along * (widthHalf * 0.6f);
    m.surface = {Material::Brick, {0.8f, 0.7f, 0.65f}};
    m.box({cc.x, top + (rise + 1.2f) * 0.5f, cc.y}, {0.45f, (rise + 1.2f) * 0.5f, 0.45f}, kNoBottom);

    const Wall fw = footprintWalls(b.min, b.max, 0.0f)[std::size_t(p.front)];
    const float W = fw.width;
    if (lod <= 1 && p.roof == VictorianRoof::FrontGable) {  // attic window in the gable
        const float y0 = top + 0.3f, h = 2.0f;
        const float half = run * (1.0f - (y0 + h - top) / rise);
        if (half > 0.9f) {
            Frame g = fw.frame;
            g.origin = g.at(0, 0, 0.2f);  // proud of the gable (its glass is recessed)
            WindowSpec a = defaultWindow(WindowKind::Arched);
            a.width = 0.9f, a.height = 1.4f, a.sill = 0.3f, a.trimSurface = trim;
            a.frameSurface = f.a.frameSurface;
            addWindowModule(m, g, {{W * 0.5f - 0.9f, y0}, {W * 0.5f + 0.9f, y0 + h}}, a, f.wall,
                            windowId(rng::hash(p.seed, 40), Glass::Home), lod);
        }
    }
    if (lod <= 1 && p.dormers > 0) {  // on the front slope
        const float s = 0.9f, base = top + rise * (s + kOverhang) / run;
        WindowSpec d = defaultWindow(WindowKind::Dormer);
        d.frameSurface = f.a.frameSurface;
        d.trimSurface = trim;
        const float h = 0.25f + d.height + 0.3f, back = (h + 0.8f) * run / rise + 0.3f;
        Frame df = fw.frame;
        df.origin = df.at(0, 0, -s);
        for (int i = 0; i < p.dormers; ++i)
            addDormer(m, df, W * float(i + 1) / float(p.dormers + 1), base, back, d, f.wall,
                      p.roofSurface, windowId(rng::hash(p.seed, 50 + i), Glass::Home), lod);
    }

    const float sideSign = p.turretCorner == 0 ? -1.0f : 1.0f;
    if (p.turret) {
        const glm::vec3 corner = fw.frame.at(p.turretCorner == 0 ? 0.0f : W, 0, 0);
        const glm::vec3 diag = glm::normalize(fw.frame.out + sideSign * fw.frame.right);
        const glm::vec3 tc = corner + diag * (kTurretR * 0.55f);
        const float th = top + 0.6f;
        m.surface = f.wall;
        m.cylinder(tc, kTurretR, th, segments(lod), false);
        for (int floor = 0; floor < f.floors && lod <= 1; ++floor) {
            const float y0 = kFoundation + (floor == 0 ? 0.0f : f.groundHeight + float(floor - 1) * f.floorHeight);
            for (int k = -1; k <= 1; ++k) {
                const float a = float(k) * kPi / 3.0f, ca = std::cos(a), sa = std::sin(a);
                const glm::vec3 d{diag.x * ca - diag.z * sa, 0.0f, diag.x * sa + diag.z * ca};
                turretWindow(m, tc, d, kTurretR, y0 + 0.8f, 0.7f, 1.5f, trim,
                             windowId(rng::hash(p.seed, 60, floor, k), Glass::Home), lod);
            }
        }
        m.surface = trim;
        m.cylinder(tc + glm::vec3(0, th, 0), kTurretR + 0.15f, 0.25f, segments(lod), true);
        m.surface = p.roofSurface;
        m.cone(tc + glm::vec3(0, th + 0.25f, 0), kTurretR + 0.3f, kTurretR * 2.8f, segments(lod), true);
    }

    if (p.porch) addPorch(m, p, top, lod);
}

}  // namespace gen
