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
    for (int floor = 0; floor < s.floors; ++floor) {
        const float y0 = storeyY(s, floor), y1 = floor == 0 ? gh : y0 + s.floorHeight;
        const Surface& wallS = floor == 0 ? s.groundWall : s.wall;
        for (int i = 0; i < rep.count; ++i) {
            const Rect cell{{c + rep.step * float(i), y0}, {c + rep.step * float(i + 1), y1}};
            const WindowSpec& spec = windowAt(s, floor, i, rep.count, front);
            const std::uint32_t id = windowId(rng::hash(s.seed, face, floor, i), spec.glass);
            if (spec.kind == WindowKind::Bay) addBay(m, f, cell, spec, wallS, spec.trimSurface, id, lod);
            else addWindowModule(m, f, cell, spec, wallS, id, lod);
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
