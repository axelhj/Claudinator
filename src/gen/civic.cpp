// Civic building: a court or town hall. A symmetric brick or stone block on a raised plinth,
// a columned portico under a pediment (a clock in it) over the steps, a cornice, a low hipped
// roof with a cupola, and a flagpole beside the steps. Built facing +z round the origin, then
// turned to `front` and moved onto the box.
#include "gen/building.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace gen {
namespace {

constexpr float kMargin = 0.9f;        // portico: past the outer columns
constexpr float kEntablature = 1.0f;   // the beam over the columns, up to the eave
constexpr float kOverhang = 0.4f;      // hip roof
constexpr float kTread = 0.34f, kRiser = 0.18f;
constexpr float kRoofSlope = 0.45f, kPedimentSlope = 0.32f;

// Sizes in the canonical frame: block w along the front (x), d deep (z), front wall at z = d/2.
struct Layout {
    float w, d, pw, pd, run;
    int risers;
    float eave, colTop, hipRise, pedRise, poleX, poleZ, poleH;
};

Layout layout(const CivicParams& p) {
    Layout l;
    const bool alongX = p.front == 0 || p.front == 2;
    l.w = alongX ? p.box.size().x : p.box.size().y;
    l.d = alongX ? p.box.size().y : p.box.size().x;
    l.pw = p.spacing * float(p.columns - 1) + 2.0f * kMargin;
    l.pd = p.porticoDepth;
    l.risers = std::max(2, int(std::ceil(p.plinth / kRiser)));
    l.run = float(l.risers - 1) * kTread;
    l.eave = p.plinth + facadeHeight(p.facade);
    l.colTop = l.eave - kEntablature;
    l.hipRise = kRoofSlope * (std::min(l.w, l.d) * 0.5f + kOverhang);
    l.pedRise = kPedimentSlope * (l.pw * 0.5f + 0.2f);
    l.poleX = std::max(std::min(l.pw * 0.5f + 2.0f, l.w * 0.5f - 1.8f), l.pw * 0.5f + 0.8f);
    l.poleZ = l.d * 0.5f + 1.6f;
    l.poleH = l.eave + 2.5f;
    return l;
}

// Canonical (x, z) to the building's turn (front 0 = +z, 1 = +x, 2 = -z, 3 = -x).
glm::vec3 turn(glm::vec3 v, int front) {
    switch (front) {
        case 1: return {v.z, v.y, -v.x};
        case 2: return {-v.x, v.y, -v.z};
        case 3: return {-v.z, v.y, v.x};
        default: return v;
    }
}

LocalBox placed(const CivicParams& p, glm::vec3 lo, glm::vec3 hi) {
    const glm::vec3 c(p.box.centre().x, 0.0f, p.box.centre().y);
    const glm::vec3 a = turn(lo, p.front) + c, b = turn(hi, p.front) + c;
    return {glm::min(a, b), glm::max(a, b)};
}

constexpr std::array<glm::vec3, 4> kStone{{{0.86f, 0.82f, 0.72f},
                                           {0.78f, 0.76f, 0.72f},
                                           {0.9f, 0.88f, 0.82f},
                                           {0.8f, 0.72f, 0.6f}}};
constexpr std::array<glm::vec3, 3> kBrick{{{0.85f, 0.6f, 0.5f}, {0.7f, 0.5f, 0.42f}, {0.95f, 0.8f, 0.7f}}};
constexpr std::array<glm::vec3, 4> kFlags{{{0.1f, 0.2f, 0.6f}, {0.7f, 0.1f, 0.1f}, {0.1f, 0.45f, 0.25f}, {0.9f, 0.75f, 0.1f}}};

}  // namespace

CivicParams randomCivic(Rng& r, Footprint lot, int front, std::uint64_t seed) {
    CivicParams p;
    p.seed = seed;
    p.front = front;
    const bool alongX = front == 0 || front == 2;
    const float lw = alongX ? lot.size().x : lot.size().y, ld = alongX ? lot.size().y : lot.size().x;
    p.columns = lw > 30.0f && r.chance(0.6f) ? 6 : 4;
    p.spacing = r.uniform(2.6f, 3.2f);
    p.porticoDepth = r.uniform(3.2f, 4.2f);
    p.plinth = r.uniform(0.9f, 1.5f);
    const float pw = p.spacing * float(p.columns - 1) + 2.0f * kMargin;
    const float run = float(std::max(2, int(std::ceil(p.plinth / kRiser))) - 1) * kTread;
    const float w = std::max(std::min(lw - 2.0f, pw + r.uniform(8.0f, 18.0f)), pw + 2.0f);
    const float d = std::clamp(ld - 2.0f - p.porticoDepth - run - r.uniform(0.0f, 4.0f), 8.0f, std::min(w * 0.9f, 22.0f));
    p.box = frontBox(lot, front, w, d, 1.0f + p.porticoDepth + run);

    FacadeSpec& f = p.facade;
    f.seed = seed;
    f.floors = r.chance(0.2f) ? 3 : 2;
    f.groundHeight = r.uniform(4.4f, 5.0f);
    f.floorHeight = r.uniform(3.9f, 4.4f);
    f.corner = r.uniform(0.9f, 1.4f);
    // An odd number of bays, so the door is in the middle.
    int bays = std::max(3, int(std::round((w - 2.0f * f.corner) / r.uniform(3.2f, 3.8f))));
    bays += 1 - bays % 2;
    f.bay = (w - 2.0f * f.corner) / float(bays);
    p.stone = {Material::Concrete, r.pick(kStone)};
    const bool brick = r.chance(0.5f);
    f.wall = f.groundWall = brick ? Surface{Material::Brick, r.pick(kBrick)} : p.stone;
    WindowSpec win = randomWindow(r, r.chance(0.5f) ? WindowKind::Arched : WindowKind::Sash);
    win.width = std::min(r.uniform(1.2f, 1.45f), f.bay - 1.0f);
    win.height = std::min(r.uniform(2.3f, 2.8f), f.floorHeight - win.sill - 0.6f);
    win.lintel = win.sillTrim = true;
    win.shutters = false;
    win.trimSurface = brick ? p.stone : Surface{Material::Concrete, p.stone.tint * 0.92f};
    f.a = f.b = win;
    f.rhythm = 0;
    f.rhythmLength = 1;
    f.symmetric = true;
    f.door = true;
    f.doorSpec = defaultDoor();
    f.doorSpec.width = 1.8f, f.doorSpec.height = 3.0f;
    f.doorSpec.frameSurface = {Material::TrimPaint, r.chance(0.5f) ? glm::vec3(0.25f, 0.15f, 0.1f) : glm::vec3(0.15f, 0.25f, 0.2f)};
    p.trim = {Material::TrimPaint, {0.93f, 0.92f, 0.88f}};
    p.roof = r.chance(0.6f) ? Surface{Material::StandingSeam, {0.42f, 0.46f, 0.5f}} : Surface{Material::Shingles, glm::vec3(0.5f)};
    p.dome = r.chance(0.6f) ? Surface{Material::StandingSeam, {0.45f, 0.66f, 0.56f}} : Surface{Material::StandingSeam, {0.85f, 0.68f, 0.32f}};
    p.cupola = r.chance(0.8f);
    p.clock = r.chance(0.7f);
    p.flag = r.pick(kFlags);
    p.poleSide = r.chance(0.5f) ? 1 : -1;
    return p;
}

void generateCivic(MeshBuilder& m, const CivicParams& p, int lod) {
    const Layout l = layout(p);
    const std::size_t first = m.size();
    const float hw = l.w * 0.5f, hd = l.d * 0.5f, ph = p.plinth;
    const float pz0 = hd + 0.3f, pz1 = hd + l.pd, half = l.pw * 0.5f + 0.3f;
    const int segs = lod == 0 ? 16 : lod == 1 ? 10 : 6;

    // Plinth under the block and the portico; steps down from the portico's front.
    m.surface = p.stone;
    m.box({0.0f, ph * 0.5f, 0.0f}, {hw + 0.3f, ph * 0.5f, hd + 0.3f}, kNoBottom);
    m.box({0.0f, ph * 0.5f, (pz0 + pz1) * 0.5f}, {half, ph * 0.5f, (pz1 - pz0) * 0.5f}, kNoBottom & ~kBack);
    for (int k = 1; k < l.risers; ++k) {
        const float top = ph * float(l.risers - k) / float(l.risers);
        const float z0 = pz1 + float(k - 1) * kTread;
        m.box({0.0f, top * 0.5f, z0 + kTread * 0.5f}, {half, top * 0.5f, kTread * 0.5f}, kNoBottom & ~kBack);
    }

    // The block: facades, a belt course and a cornice, the hipped roof.
    const Footprint block{{-hw, -hd}, {hw, hd}};
    facadeAround(m, block, p.facade, 0, lod, ph);
    if (lod < 2) {
        m.surface = p.stone;
        m.trimBand(block.min, block.max, l.eave - 0.55f, l.eave, 0.3f);
        if (lod == 0) m.trimBand(block.min, block.max, ph + p.facade.groundHeight - 0.2f, ph + p.facade.groundHeight, 0.08f);
    }
    m.surface = p.roof;
    m.hipRoof(block.min, block.max, l.eave, l.hipRise, kOverhang);

    // Portico: columns, the entablature over them, the pediment (its roof runs back into the
    // main one) with a clock in it.
    const float zc = pz1 - 0.6f, colH = l.colTop - ph, cr = std::clamp(colH / 18.0f, 0.3f, 0.45f);
    m.surface = p.trim;
    for (int i = 0; i < p.columns; ++i) {
        const float x = -l.pw * 0.5f + kMargin + float(i) * p.spacing;
        m.cylinder({x, ph, zc}, cr, colH, segs, false);
        if (lod > 0) continue;
        m.box({x, ph + 0.15f, zc}, {cr + 0.12f, 0.15f, cr + 0.12f}, kNoBottom);
        m.box({x, l.colTop - 0.15f, zc}, {cr + 0.1f, 0.15f, cr + 0.1f}, kNoBottom);
    }
    const float ez1 = pz1 - 0.15f;
    m.box({0.0f, l.colTop + kEntablature * 0.5f, (hd + ez1) * 0.5f}, {l.pw * 0.5f + 0.15f, kEntablature * 0.5f, (ez1 - hd) * 0.5f}, kNoBack);
    const float back = std::min(l.pedRise / kRoofSlope + 0.2f, hd);
    m.surface = p.roof;
    m.gableRoof({-l.pw * 0.5f - 0.2f, hd - back}, {l.pw * 0.5f + 0.2f, ez1 + 0.1f}, l.eave, l.pedRise, false, 0.25f, &p.trim);
    if (p.clock && lod == 0) {
        const float cy = l.eave + l.pedRise * 0.38f, rad = std::min(0.6f, l.pedRise * 0.28f);
        const Frame f{{0.0f, cy, ez1 + 0.1f}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
        std::vector<glm::vec2> rim, dial;
        for (int i = 0; i < 16; ++i) {
            const float a = float(i) * 6.2831853f / 16.0f;
            rim.push_back((rad + 0.08f) * glm::vec2(std::cos(a), std::sin(a)));
            dial.push_back(rad * glm::vec2(std::cos(a), std::sin(a)));
        }
        m.surface = {Material::TrimPaint, {0.12f, 0.12f, 0.12f}};
        m.polygon(f, rim, 0.02f);
        m.surface = {Material::TrimPaint, {0.95f, 0.94f, 0.88f}};
        m.polygon(f, dial, 0.035f);
        m.surface = {Material::TrimPaint, {0.08f, 0.08f, 0.08f}};
        m.face(f, {{-0.03f, -0.03f}, {0.03f, rad * 0.85f}}, 0.05f);  // 3 o'clock
        m.face(f, {{-0.03f, -0.035f}, {rad * 0.55f, 0.035f}}, 0.05f);
    }

    // Cupola on the ridge: a square base, an eight-sided drum, a dome and a finial.
    if (p.cupola) {
        const float top = l.eave + l.hipRise;
        m.surface = p.trim;
        m.box({0.0f, top + 0.15f, 0.0f}, {1.2f, 0.75f, 1.2f}, kNoBottom);
        m.cylinder({0.0f, top + 0.9f, 0.0f}, 0.95f, 1.6f, 8, false);
        if (lod < 2) m.cylinder({0.0f, top + 2.5f, 0.0f}, 1.15f, 0.15f, 8, true);
        m.surface = p.dome;
        m.cone({0.0f, top + (lod < 2 ? 2.65f : 2.5f), 0.0f}, 1.15f, 1.5f, segs);
        if (lod < 2) {
            m.surface = {Material::Aluminum, {0.85f, 0.7f, 0.35f}};
            m.cylinder({0.0f, top + 4.0f, 0.0f}, 0.05f, 1.0f, 6, true);
        }
    }

    // Flagpole beside the steps, the flag flying outward.
    const float px = l.poleX * float(p.poleSide);
    m.surface = p.stone;
    m.box({px, 0.2f, l.poleZ}, {0.35f, 0.2f, 0.35f}, kNoBottom);
    m.surface = {Material::Aluminum, {0.85f, 0.85f, 0.85f}};
    m.cylinder({px, 0.4f, l.poleZ}, 0.07f, l.poleH - 0.4f, lod == 0 ? 8 : 5, true);
    if (lod < 2) {
        m.surface = {Material::Cloth, p.flag};
        m.box({px + float(p.poleSide) * 0.87f, l.poleH - 0.65f, l.poleZ}, {0.8f, 0.5f, 0.015f}, kAllFaces);
    }

    // Turn and move onto the box.
    const glm::vec3 c(p.box.centre().x, 0.0f, p.box.centre().y);
    for (std::size_t i = first; i < m.size(); ++i) {
        Vertex& v = m.vertices()[i];
        v.pos = turn(v.pos, p.front) + c;
        v.normal = turn(v.normal, p.front);
    }
}

Footprint civicFootprint(const CivicParams& p) {
    const Layout l = layout(p);
    const LocalBox b = placed(p, {-l.w * 0.5f - 0.3f, 0.0f, -l.d * 0.5f - 0.3f}, {l.w * 0.5f + 0.3f, 1.0f, l.d * 0.5f + l.pd + l.run});
    return {{b.min.x, b.min.z}, {b.max.x, b.max.z}};
}

std::vector<LocalBox> civicBoxes(const CivicParams& p) {
    const Layout l = layout(p);
    const float hd = l.d * 0.5f, ph = p.plinth, pz1 = hd + l.pd, half = l.pw * 0.5f + 0.3f;
    std::vector<LocalBox> out{placed(p, {-l.w * 0.5f - 0.3f, 0.0f, -hd - 0.3f}, {l.w * 0.5f + 0.3f, ph, hd + 0.3f}),
                              placed(p, {-half, 0.0f, hd}, {half, ph, pz1})};
    for (int k = 1; k < l.risers; ++k) {
        const float z0 = pz1 + float(k - 1) * kTread;
        out.push_back(placed(p, {-half, 0.0f, z0}, {half, ph * float(l.risers - k) / float(l.risers), z0 + kTread}));
    }
    const float zc = pz1 - 0.6f, cr = std::clamp((l.colTop - ph) / 18.0f, 0.3f, 0.45f);
    for (int i = 0; i < p.columns; ++i) {
        const float x = -l.pw * 0.5f + kMargin + float(i) * p.spacing;
        out.push_back(placed(p, {x - cr, ph, zc - cr}, {x + cr, l.colTop, zc + cr}));
    }
    out.push_back(placed(p, {-l.pw * 0.5f - 0.2f, l.colTop, hd}, {l.pw * 0.5f + 0.2f, l.eave + l.pedRise, pz1}));
    const float px = l.poleX * float(p.poleSide);
    out.push_back(placed(p, {px - 0.35f, 0.0f, l.poleZ - 0.35f}, {px + 0.35f, l.poleH, l.poleZ + 0.35f}));
    return out;
}

}  // namespace gen
