#include "gen/fence.hpp"

#include "rng.hpp"

#include <algorithm>
#include <cmath>

namespace gen {
namespace {

constexpr float kPanel = 2.4f;  // m between posts
constexpr unsigned kNoBottomFaces = kAllFaces & ~kBottom;

struct Look {
    FencePattern pattern;
    float post;  // post width; 0 = none
    Surface postSurface;
};

Look lookOf(const FenceSpec& s) {
    const Surface paint{Material::Fence, s.color};
    switch (s.style) {
        case FenceStyle::Picket: return {FencePattern::Picket, 0.09f, paint};
        case FenceStyle::Board: return {FencePattern::Board, 0.1f, paint};
        case FenceStyle::ChainLink:
            return {FencePattern::ChainLink, 0.06f, {Material::Aluminum, {0.75f, 0.75f, 0.72f}}};
        case FenceStyle::Iron: return {FencePattern::Iron, 0.07f, paint};
        case FenceStyle::PostRail: return {FencePattern::Rails, 0.13f, paint};
        default: return {FencePattern::Solid, 0.0f, paint};
    }
}

// A frame on the segment a -> b (3D): x along it, y up-ish, z out (horizontal).
Frame segmentFrame(glm::vec3 a, glm::vec3 b, bool followSlope) {
    Frame f;
    f.origin = a;
    glm::vec3 d = b - a;
    if (!followSlope) d.y = 0.0f;
    f.right = glm::normalize(d);
    f.out = glm::normalize(glm::cross(f.right, glm::vec3(0, 1, 0)));
    f.up = glm::cross(f.out, f.right);
    return f;
}

// Two-sided cut-out quad from a to b (bottoms at y0a / y0b), height h, top leaning by `lean`.
void panel(MeshBuilder& m, glm::vec2 a, glm::vec2 b, float y0, float h, float u0, float lean) {
    const glm::vec2 d = glm::normalize(b - a);
    const glm::vec3 n(-d.y, 0.0f, d.x);
    const glm::vec3 pa(a.x, y0, a.y), pb(b.x, y0, b.y), up(0.0f, h, 0.0f);
    const glm::vec3 ta = pa + up + n * lean, tb = pb + up + n * lean;
    const float u1 = u0 + glm::length(b - a);
    m.quad(pa, pb, tb, ta, {u0, 0}, {u1, 0}, {u1, h}, {u0, h});
    m.quad(pb, pa, ta, tb, {u1, 0}, {u0, 0}, {u0, h}, {u1, h});
}

}  // namespace

std::uint32_t fenceId(FencePattern p, float height) {
    const std::uint32_t cm = std::uint32_t(std::clamp(height * 100.0f, 0.0f, 4095.0f));
    return std::uint32_t(p) | cm << 8;
}

std::vector<Vertex> fencePanelMesh(float length, float height, std::uint32_t windowId, glm::vec3 color) {
    std::vector<Vertex> v;
    MeshBuilder m(v);
    m.surface = {Material::Fence, color};
    m.windowId = windowId;
    panel(m, {-0.5f * length, 0.0f}, {0.5f * length, 0.0f}, -0.5f * height, height, 0.0f, 0.0f);
    return v;
}

void fenceRun(MeshBuilder& m, const std::vector<glm::vec2>& pts, const FenceSpec& s,
              const GroundFn& ground, int lod, std::vector<FencePanel>* sink) {
    if (lod >= 2 || pts.size() < 2) return;
    Rng r(s.seed);
    const Look look = lookOf(s);
    const std::uint32_t id = fenceId(look.pattern, s.height);
    const Surface saved = m.surface;
    float u = 0.0f;  // distance along the run (pattern continuity)
    for (std::size_t i = 1; i < pts.size(); ++i) {
        const glm::vec2 a = pts[i - 1], b = pts[i];
        const float len = glm::length(b - a);
        if (len < 1e-3f) continue;
        const int panels = std::max(1, int(std::ceil(len / kPanel)));
        for (int k = 0; k < panels; ++k) {
            const glm::vec2 p = glm::mix(a, b, float(k) / panels), q = glm::mix(a, b, float(k + 1) / panels);
            const float gp = ground(p), gq = ground(q), base = std::max(gp, gq) - 0.03f;
            const float pu = u + len * float(k) / panels;
            const bool detail = lod == 0 || sink;  // the same random draws as LOD 0
            const bool gone = detail && r.chance(s.missing);
            const float lean = detail && r.chance(s.lean) ? r.uniform(-0.25f, 0.25f) : 0.0f;
            const float jitter = r.uniform(-0.08f, 0.08f);
            switch (s.style) {
                case FenceStyle::Hedge:
                case FenceStyle::BrickWall:
                case FenceStyle::DryStone: {
                    // Blocks: a hedge overlaps its neighbours to hide the steps; walls follow
                    // the slope (dry stone) or step (brick) and get a cap.
                    const bool slope = s.style == FenceStyle::DryStone;
                    const float w = s.style == FenceStyle::Hedge ? 0.75f
                                    : s.style == FenceStyle::BrickWall ? 0.28f : 0.6f;
                    const float over = s.style == FenceStyle::Hedge ? 0.3f : 0.0f;
                    const float y = slope ? gp : base;
                    const Frame f = segmentFrame({p.x, y, p.y}, {q.x, slope ? gq : base, q.y}, slope);
                    const float l = slope ? glm::length(glm::vec3(q.x - p.x, gq - gp, q.y - p.y))
                                          : glm::length(q - p);
                    const float h = s.height + (s.style == FenceStyle::BrickWall ? 0.0f : jitter);
                    m.surface = s.style == FenceStyle::Hedge ? Surface{Material::Hedge, s.color}
                                : s.style == FenceStyle::BrickWall ? Surface{Material::Brick, s.color}
                                                                   : Surface{Material::Rock, s.color};
                    m.block(f, {{-over, -0.4f}, {l + over, h}}, -w * 0.5f, w * 0.5f, kNoBottomFaces);
                    if (sink) sink->push_back({{p.x, base, p.y}, {q.x, base, q.y}, h, w, true, 0, s.color});
                    if (s.style == FenceStyle::BrickWall && lod == 0) {
                        m.surface = {Material::Concrete, {0.85f, 0.83f, 0.8f}};
                        m.block(f, {{-0.02f, h}, {l + 0.02f, h + 0.07f}}, -w * 0.5f - 0.03f,
                                w * 0.5f + 0.03f, kNoBottomFaces);
                    }
                    break;
                }
                default: {
                    m.surface = {Material::Fence, s.color};
                    m.windowId = id;
                    if (!gone) panel(m, p, q, base, s.height, pu, lean);
                    if (sink && !gone && lean == 0.0f)  // a leaning panel stays (it is drawn leaning)
                        sink->push_back({{p.x, base, p.y}, {q.x, base, q.y}, s.height, 0.06f, false, id, s.color});
                    m.windowId = 0;
                    if (lod != 0) break;
                    // Posts at both ends of the first panel, then at each panel's far end.
                    m.surface = look.postSurface;
                    const float hp = look.post * 0.5f;
                    for (int e = (k == 0 ? 0 : 1); e < 2; ++e) {
                        const glm::vec2 at = e == 0 ? p : q;
                        const float g = e == 0 ? gp : gq;
                        const float top = base + s.height + (s.style == FenceStyle::Iron ? 0.02f : 0.08f);
                        m.box({at.x, (g - 0.3f + top) * 0.5f, at.y}, {hp, (top - g + 0.3f) * 0.5f, hp},
                              kNoBottomFaces);
                    }
                    if (s.style == FenceStyle::ChainLink && !gone) {
                        // Top rail, and barbed wire on outriggers above it.
                        const Frame f = segmentFrame({p.x, base, p.y}, {q.x, base, q.y}, false);
                        const float l = glm::length(q - p);
                        m.block(f, {{0.0f, s.height - 0.02f}, {l, s.height + 0.02f}}, -0.02f, 0.02f, kNoBottomFaces);
                        if (s.barbed) {
                            m.surface = {Material::Aluminum, {0.35f, 0.35f, 0.33f}};
                            for (int w = 1; w <= 3; ++w)
                                m.block(f, {{0.0f, s.height + 0.12f * w}, {l, s.height + 0.12f * w + 0.012f}},
                                        0.04f * w - 0.006f, 0.04f * w + 0.006f, kNoBottomFaces);
                        }
                    }
                    break;
                }
            }
        }
        u += len;
    }
    m.surface = saved;
}

}  // namespace gen
