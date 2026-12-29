#include "gen/fence.hpp"
#include "gen/plant_parts.hpp"

#include "rng.hpp"
#include "damage.hpp"

#include <algorithm>
#include <cmath>

namespace gen {
namespace {

constexpr float kPanel = 2.4f;                    
constexpr unsigned kNoBottomFaces = kAllFaces & ~kBottom;

struct Look {
    FencePattern pattern;
    float post;                         
    Surface postSurface;
};

Look lookOf(const FenceSpec& s) {
    const Surface paint{Material::Fence, s.color};
    switch (s.style) {
        case FenceStyle::Picket: return {FencePattern::Picket, 0.09f, paint};
        case FenceStyle::Board: return {FencePattern::Board, 0.1f, paint};
        case FenceStyle::ChainLink:
            return {FencePattern::ChainLink, 0.06f, {Material::Fence, {0.75f, 0.75f, 0.72f}}};
        case FenceStyle::Iron: return {FencePattern::Iron, 0.07f, paint};
        case FenceStyle::PostRail: return {FencePattern::Rails, 0.13f, paint};
        default: return {FencePattern::Solid, 0.0f, paint};
    }
}

                                                                                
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

                                                                                              

void hedge(MeshBuilder& m, const Frame& f, float length, float h, const FenceSpec& s, int k, int lod) {
    Rng r(rng::hash(s.seed,k,0xED6E));
    const auto style = rng::hash(s.seed,0x5E7) % 3;
    const float wild = .32f + float(style)*.34f, w = .34f + wild*r.uniform(.04f,.16f);
    const float bevel = .11f + .23f*wild;
    const float peak = h + wild*r.uniform(.04f,.16f);
    const glm::vec2 profile[] = {{-.32f,w},{h-bevel,w},{h,w-bevel},{peak,0.f},
                                 {h,bevel-w},{h-bevel,-w},{-.32f,-w}};
    const auto tint = s.color * glm::vec3(r.uniform(.78f,1.14f),r.uniform(.82f,1.06f),.84f);
    const auto point = [&](int i, float t) {
        const float y = profile[i].x - (i==0 || i==6 ? 0.f : wild*.15f);
        return f.at(t,y,profile[i].y*.86f);
    };
    for (int i = 0; i < 6; ++i) {
        const float u = -.075f, v = length+.075f;
        m.surface = {Material::Hedge,tint*(i == 0 || i == 5 ? .96f : 1.16f)};
        const float step = glm::length(profile[i]-profile[i+1]);
        m.quad(point(i,u),point(i,v),point(i+1,v),point(i+1,u),{0,0},{2*length,0},{2*length,2*step},{0,2*step});
        for (int end : {0,1}) {
            const float x = end ? v : u;
            m.tri(f.at(x,-.32f,0),point(i+end,x),point(i+1-end,x),{.5f,0},profile[i+end],profile[i+1-end]);
        }
    }

    const int clumps=std::max(1,int(std::round(length/.81f)));
    for (int j=0;j<clumps;++j) {
        const float x=length*(j+r.uniform(.36f,.64f))/clumps;
        const auto c=f.at(x,h-.22f+wild*r.uniform(-.16f,.12f),r.uniform(-.08f,.08f));
        const auto radii=glm::vec3(.48f+wild*.12f,.29f+wild*.2f,.48f+wild*.12f);
        const auto shade=glm::vec3(.84f,1.11f,.66f)*tint*r.uniform(.8f,1.14f);
        plant::shell(m.vertices(),c,radii,0,.24f,r,f.at(x,h*.32f,0),{Material::Leaves,shade,plant::kLeafShell});
    }
    if (lod) return;

    const int shoots=4+int(style);
    for (int j=0; j<shoots; ++j) {
        const float x = length*(j+.5f)/shoots;
        const float side = j%2 ? 1.f : -1.f;
        const float y = j%3 ? h+r.uniform(-.09f,.12f)*wild : h*r.uniform(.52f,.87f);
        const auto c = f.at(x,y,side*(w-(y<h*.9f ? 0.f : .1f)));
        const auto shade = glm::vec3(1.11f,1.42f,.72f)*tint*(.48f+.82f*y/h);
        plant::leafCards(m.vertices(),c,{.27f,.15f,.14f},2,.42f+.18f*wild,r,
                         f.at(x,h*.45f,0),{Material::Leaves,shade,plant::kSmallLeaves});
    }
}

void panel(MeshBuilder& m, glm::vec2 a, glm::vec2 b, float y0, float h, float u0, float lean) {
    const glm::vec2 d = glm::normalize(b - a);
    const glm::vec3 n(-d.y, 0.0f, d.x);
    const glm::vec3 pa(a.x, y0, a.y), pb(b.x, y0, b.y), up(0.0f, h, 0.0f);
    const glm::vec3 ta = pa + up + n * lean, tb = pb + up + n * lean;
    const float u1 = u0 + glm::length(b - a);
    m.quad(pa, pb, tb, ta, {u0, 0}, {u1, 0}, {u1, h}, {u0, h});
    m.quad(pb, pa, ta, tb, {u1, 0}, {u0, 0}, {u0, h}, {u1, h});
}

}              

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
    // Posts and tension wires rotate with the detached sheet.
    m.windowId = windowId & 0x80000000u;
    const auto kind = FencePattern(windowId & 15u);
    const bool wire = kind == FencePattern::ChainLink;
    const float hp = wire ? .03f : kind == FencePattern::Rails ? .065f : .045f;
    if (wire) m.surface = {Material::Fence, {.75f, .75f, .72f}};
    for (float end : {-.5f,.5f})
        m.box({end*length,.025f,0}, {hp,height*.5f+.05f,hp});
    if (wire) {
        m.box({0,height*.5f,0},{.5f*length,.02f,.02f});
        if (windowId & (1u<<20)) for (int w=1;w<=3;++w)
            m.box({0,height*.5f+.12f*w,.04f*w},{.5f*length,.006f,.006f});
    }
    return v;
}

void fenceRun(MeshBuilder& m, const std::vector<glm::vec2>& pts, const FenceSpec& s,
              const GroundFn& ground, int lod, std::vector<FencePanel>* sink,const fire::Cell* damage) {
    if (lod >= 2 || pts.size() < 2) return;
    Rng r(s.seed);
    const Look look = lookOf(s);
    const std::uint32_t id = fenceId(look.pattern, s.height) | (s.barbed ? 1u<<20 : 0u);
    const Surface saved = m.surface;
    float u = 0.0f;                                                
    for (std::size_t i = 1; i < pts.size(); ++i) {
        const glm::vec2 a = pts[i - 1], b = pts[i];
        const float len = glm::length(b - a);
        if (len < 1e-3f) continue;
        const int panels = std::max(1, int(std::ceil(len / kPanel)));
        for (int k = 0; k < panels; ++k) {
            const glm::vec2 p = glm::mix(a, b, float(k) / panels), q = glm::mix(a, b, float(k + 1) / panels);
            const float gp = ground(p), gq = ground(q), base = std::max(gp, gq) - 0.03f;
            const float pu = u + len * float(k) / panels;
            const bool detail = lod == 0 || sink || s.style==FenceStyle::Hedge;
            const bool gone = detail && r.chance(s.missing);
            const float lean = detail && r.chance(s.lean) ? r.uniform(-0.25f, 0.25f) : 0.0f;
            const float jitter = r.uniform(-0.08f, 0.08f);
            // Collision generation and both mesh levels share the local midpoint.
            if (damage && flammable(s.style) && damage->burntFence((p+q)*.5f)) {
                if (!lod) {
                    m.surface = {Material::Rock,{.063f,.049f,.041f}};
                    m.box({q.x,gq+.04f,q.y},{.065f,.10f,.065f},kNoBottomFaces);
                }
                continue;
            }
            switch (s.style) {
                case FenceStyle::Hedge:
                case FenceStyle::BrickWall:
                case FenceStyle::DryStone: {
                                                                                              
                                                                           
                    const bool slope = s.style != FenceStyle::BrickWall;
                    const float w = s.style == FenceStyle::Hedge ? 0.75f
                                    : s.style == FenceStyle::BrickWall ? 0.28f : 0.6f;

                    const float y = slope ? gp : base;
                    const Frame f = segmentFrame({p.x, y, p.y}, {q.x, slope ? gq : base, q.y}, slope);
                    const float l = slope ? glm::length(glm::vec3(q.x - p.x, gq - gp, q.y - p.y))
                                          : glm::length(q - p);
                    const float h = s.height + (s.style == FenceStyle::BrickWall ? 0.0f : jitter);
                    m.surface = s.style == FenceStyle::Hedge ? Surface{Material::Hedge, s.color}
                                : s.style == FenceStyle::BrickWall ? Surface{Material::Brick, s.color}
                                                                   : Surface{Material::Rock, s.color};
                    if (s.style == FenceStyle::Hedge) hedge(m,f,l,h,s,k,lod);
                    else m.block(f, {{0, -0.4f}, {l, h}}, -w * 0.5f, w * 0.5f, kNoBottomFaces);
                    if (sink) sink->push_back({{p.x, base, p.y}, {q.x, base, q.y}, h, w, true, 0, s.color, s.style});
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
                    if (sink && !gone)
                        sink->push_back({{p.x, base, p.y}, {q.x, base, q.y}, s.height, 0.06f, false, id, s.color, s.style});
                    m.windowId = 0;
                    if (lod != 0) break;
                                                                                           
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
                                                                            
                        const Frame f = segmentFrame({p.x, base, p.y}, {q.x, base, q.y}, false);
                        const float l = glm::length(q - p);
                        m.block(f, {{0.0f, s.height - 0.02f}, {l, s.height + 0.02f}}, -0.02f, 0.02f, kNoBottomFaces);
                        if (s.barbed) {
                            m.surface = {Material::Fence, {0.35f, 0.35f, 0.33f}};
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

}                  
