#include "gen/facade.hpp"

#include <algorithm>
#include <cmath>

namespace gen {
namespace {

float storeyY(const FacadeSpec& s, int floor) {
    return floor == 0 ? 0.0f : s.groundHeight + float(floor - 1) * s.floorHeight;
}

unsigned quantize(float v, float scale, unsigned max) {
    return std::min(unsigned(std::lround(std::max(v, 0.0f) * scale)), max);
}

// Painted (LOD2) region: one quad whose uv is stretched so `count` modules of the quantized
// size in `id` fit exactly (the shader repeats the module over uv).
void paintedRegion(MeshBuilder& m, const Frame& f, Rect r, const Surface& s, std::uint32_t id,
                   glm::vec2 count) {
    if (r.w() <= 0.0f || r.h() <= 0.0f) return;
    const glm::vec2 module{float((id >> 22) & 127u) * 0.1f, float((id >> 16) & 63u) * 0.1f};
    const glm::vec2 uv = count * module;
    m.surface = s;
    m.windowId = id;
    m.quad(f.at(r.min.x, r.min.y), f.at(r.max.x, r.min.y), f.at(r.max.x, r.max.y),
           f.at(r.min.x, r.max.y), {0, 0}, {uv.x, 0}, uv, {0, uv.y});
    m.windowId = 0;
}

// One storey of continuous glazing (curtain wall or ribbon) across [x0, x1]: wall bands
// above and below, one glass strip whose uv.x counts `panes` (window.glsl varies each pane),
// head and sill reveals, frame rails, and ribbon mullions. LOD1: just the glass strip.
void stripFloor(MeshBuilder& m, const Frame& f, Rect band, const WindowSpec& a,
                const Surface& wall, int panes, std::uint32_t id, int lod) {
    const Rect o = openingIn(band, a);
    const float d = a.depth, zg = lod >= 1 ? 0.02f : -d + 0.03f;
    m.surface = {Material::Glass, a.glassTint};
    m.windowId = id | kWindowStrip;
    m.quad(f.at(o.min.x, o.min.y, zg), f.at(o.max.x, o.min.y, zg), f.at(o.max.x, o.max.y, zg),
           f.at(o.min.x, o.max.y, zg), {0, 0}, {float(panes), 0}, {float(panes), 1}, {0, 1});
    m.windowId = 0;
    if (lod >= 1) return;
    m.surface = wall;
    m.face(f, {band.min, {band.max.x, o.min.y}});
    m.face(f, {{band.min.x, o.max.y}, band.max});
    const float x0 = o.min.x, x1 = o.max.x, lo = o.min.y, hi = o.max.y, L = x1 - x0;
    m.quad(f.at(x0, lo, 0), f.at(x1, lo, 0), f.at(x1, lo, -d), f.at(x0, lo, -d), {0, 0}, {L, 0},
           {L, d}, {0, d});  // sill reveal, faces up
    m.quad(f.at(x1, hi, 0), f.at(x0, hi, 0), f.at(x0, hi, -d), f.at(x1, hi, -d), {0, 0}, {L, 0},
           {L, d}, {0, d});  // head reveal, faces down
    m.surface = a.frameSurface;
    const float fw = a.frame, zf = -d + 0.07f;
    m.block(f, {{x0, lo}, {x1, lo + fw}}, -d, zf);
    if (a.kind == WindowKind::Ribbon) {
        m.block(f, {{x0, hi - fw}, {x1, hi}}, -d, zf);
        for (int i = 1; i < panes; ++i) {
            const float x = x0 + L * float(i) / float(panes);
            m.block(f, {{x - fw * 0.5f, lo + fw}, {x + fw * 0.5f, hi - fw}}, -d, zf);
        }
    }
}

}  // namespace

float facadeHeight(const FacadeSpec& s) {
    return s.groundHeight + float(s.floors - 1) * s.floorHeight;
}

void randomRhythm(Rng& r, FacadeSpec& s) {
    s.rhythmLength = r.range(1, 5);
    s.rhythm = r.below(1u << s.rhythmLength) & ~1u;  // bay 0 is always A
    s.symmetric = r.chance(0.7f);
}

std::string rhythmString(const FacadeSpec& s) {
    std::string out;
    for (int i = 0; i < s.rhythmLength; ++i) out += (s.rhythm >> i) & 1u ? 'B' : 'A';
    return out;
}

const WindowSpec& windowAt(const FacadeSpec& s, int floor, int bay, int bays, bool front) {
    if (floor == 0) {
        if (front && s.door && bay == bays / 2) return s.doorSpec;
        if (s.groundOwn) return s.ground;
    }
    if (s.topOwn && floor > 0 && floor == s.floors - 1) return s.top;
    const int i = s.symmetric ? std::min(bay, bays - 1 - bay) : bay;
    bool useB = (s.rhythm >> (i % std::max(s.rhythmLength, 1))) & 1u;
    if (s.swapEvery > 0 && floor > 0 && floor % s.swapEvery == 0) useB = !useB;
    return useB ? s.b : s.a;
}

// Layout: bit 31 = 1 (painted), 29..30 glass class, 22..28 module width (0.1 m),
// 16..21 module height (0.1 m), 11..15 window width / module width (/31),
// 6..10 window height / module height (/31), 2..5 sill / module height (/15), 0..1 variant.
std::uint32_t paintedFacadeId(float bay, float floorHeight, const WindowSpec& w,
                              unsigned variant) {
    const Rect o = openingIn({{0, 0}, {bay, floorHeight}}, w);
    return 0x80000000u | (std::uint32_t(w.glass) & 3u) << 29 | quantize(bay, 10, 127) << 22 |
           quantize(floorHeight, 10, 63) << 16 | quantize(o.w() / bay, 31, 31) << 11 |
           quantize(o.h() / floorHeight, 31, 31) << 6 |
           quantize(o.min.y / floorHeight, 15, 15) << 2 | (variant & 3u);
}

void buildFacade(MeshBuilder& m, const Wall& wall, const FacadeSpec& s, int face, int lod) {
    const Frame& f = wall.frame;
    const float w = wall.width, H = facadeHeight(s), gh = s.groundHeight;
    const float c = std::min(s.corner, w * 0.25f);
    const Repeat rep = repeatAlong(w - 2.0f * c, s.bay);
    const bool front = face == 0;

    // Corner strips: plain wall at every LOD.
    m.surface = s.groundWall;
    m.face(f, {{0, 0}, {c, gh}});
    m.face(f, {{w - c, 0}, {w, gh}});
    m.surface = s.wall;
    m.face(f, {{0, gh}, {c, H}});
    m.face(f, {{w - c, gh}, {w, H}});

    if (lod >= 2) {
        const unsigned variant = unsigned(rng::hash(s.seed, face)) & 3u;
        const WindowSpec& g = windowAt(s, 0, 0, rep.count, false);
        paintedRegion(m, f, {{c, 0}, {w - c, gh}}, s.groundWall,
                      paintedFacadeId(rep.step, gh, g, variant), {float(rep.count), 1.0f});
        paintedRegion(m, f, {{c, gh}, {w - c, H}}, s.wall,
                      paintedFacadeId(rep.step, s.floorHeight, s.a, variant),
                      {float(rep.count), float(s.floors - 1)});
        return;
    }
    if (lod == 1) {  // the modules only add glass in front of these
        m.surface = s.groundWall;
        m.face(f, {{c, 0}, {w - c, gh}});
        m.surface = s.wall;
        m.face(f, {{c, gh}, {w - c, H}});
    }
    // Continuous glazing on the upper floors is built as strips (far fewer vertices).
    const bool strips = s.a.kind == s.b.kind && !s.topOwn &&
                        (s.a.kind == WindowKind::CurtainWall || s.a.kind == WindowKind::Ribbon);
    // Above detailFloors, LOD0 modules drop to flat glass on a plain wall (tall buildings).
    const int detail = std::min(s.detailFloors, s.floors);
    if (lod == 0 && detail < s.floors) {
        m.surface = s.wall;
        m.face(f, {{c, storeyY(s, detail)}, {w - c, H}});
    }
    for (int floor = 0; floor < s.floors; ++floor) {
        const float y0 = storeyY(s, floor), y1 = floor == 0 ? gh : y0 + s.floorHeight;
        const Surface& wallS = floor == 0 ? s.groundWall : s.wall;
        if (strips && floor > 0) {
            const int panes = s.a.kind == WindowKind::Ribbon ? repeatAlong(w - 2.0f * c, 1.4f).count
                                                             : rep.count;
            stripFloor(m, f, {{c, y0}, {w - c, y1}}, s.a, wallS, panes,
                       windowId(rng::hash(s.seed, face, floor, 999), s.a.glass),
                       floor >= detail ? std::max(lod, 1) : lod);
            continue;
        }
        const int modLod = floor >= detail ? std::max(lod, 1) : lod;
        for (int i = 0; i < rep.count; ++i) {
            const Rect cell{{c + rep.step * float(i), y0}, {c + rep.step * float(i + 1), y1}};
            const WindowSpec& spec = windowAt(s, floor, i, rep.count, front);
            const std::uint32_t id = windowId(rng::hash(s.seed, face, floor, i), spec.glass);
            if (spec.kind == WindowKind::Bay) addBay(m, f, cell, spec, wallS, spec.trimSurface, id, modLod);
            else addWindowModule(m, f, cell, spec, wallS, id, modLod);
        }
    }
    if (strips && lod == 0 && s.a.kind == WindowKind::CurtainWall && s.floors > 1) {
        m.surface = s.a.frameSurface;  // fins on every bay line, full height
        for (int i = 0; i <= rep.count; ++i) {
            const float x = c + rep.step * float(i), hw = s.a.frame * 0.5f;
            m.block(f, {{std::max(x - hw, c), gh}, {std::min(x + hw, w - c), H}}, -s.a.depth, 0.16f);
        }
    }
}

void buildFacadeShowcase(std::vector<Vertex>& out) {
    MeshBuilder m(out);
    Rng r(rng::hash(11, 3));
    FacadeSpec s;
    s.floors = 4;
    s.corner = 0.6f;
    s.a = randomWindow(r, WindowKind::Sash);
    s.b = randomWindow(r, WindowKind::Arched);
    s.rhythm = 0b010;  // A B A
    s.rhythmLength = 3;
    s.groundOwn = true;
    s.ground = defaultWindow(WindowKind::Storefront);
    s.topOwn = true;
    s.top = defaultWindow(WindowKind::Punched);
    s.top.height = 1.0f;
    s.groundWall = {Material::Concrete, {0.9f, 0.88f, 0.84f}};
    s.seed = 5;
    const float H = facadeHeight(s);
    for (int lod = 0; lod < 3; ++lod) {
        const glm::vec2 lo{34.0f, -24.0f + 18.0f * float(lod)}, hi = lo + glm::vec2(12, 10);
        const auto walls = footprintWalls(lo, hi, 0.0f);
        for (int i = 0; i < 4; ++i) buildFacade(m, walls[i], s, (i + 1) % 4, lod);
        m.surface = {Material::Concrete};
        const glm::vec2 c = (lo + hi) * 0.5f;
        m.box({c.x, H + 0.3f, c.y}, {6.2f, 0.3f, 5.2f});  // roof slab + cornice
    }
}

}  // namespace gen
