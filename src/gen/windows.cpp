#include "gen/windows.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace gen {
namespace {

constexpr float kPi = 3.14159265f;
constexpr int kArcSegments = 8;
constexpr float kGlassIn = 0.03f;                                                       
constexpr float kBarOut = 0.07f;                                                         
constexpr float kMuntin = 0.035f;                                
constexpr float kLod1Lift = 0.02f;                                          

const Surface kAluminum{Material::Aluminum, {0.85f, 0.86f, 0.88f}};
const Surface kDarkAluminum{Material::Aluminum, {0.25f, 0.25f, 0.27f}};
const Surface kStone{Material::Concrete, {0.95f, 0.93f, 0.88f}};

std::vector<glm::vec2> corners(Rect r) {
    return {r.min, {r.max.x, r.min.y}, r.max, {r.min.x, r.max.y}};
}

                                                                                        
void glassPoly(MeshBuilder& m, const Frame& f, const std::vector<glm::vec2>& pts, Rect o,
               float z) {
    auto uv = [&](glm::vec2 p) { return (p - o.min) / glm::vec2(o.w(), o.h()); };
    for (std::size_t i = 1; i + 1 < pts.size(); ++i)
        m.tri(f.at(pts[0].x, pts[0].y, z), f.at(pts[i].x, pts[i].y, z),
              f.at(pts[i + 1].x, pts[i + 1].y, z), uv(pts[0]), uv(pts[i]), uv(pts[i + 1]));
}

                                                                  
void steelPanel(MeshBuilder& m, const Frame& f, Rect o, float z) {
    const glm::vec2 a = o.min, b = o.max;
    m.quad(f.at(a.x, a.y, z), f.at(b.x, a.y, z), f.at(b.x, b.y, z), f.at(a.x, b.y, z),
           {a.y, a.x}, {a.y, b.x}, {b.y, b.x}, {b.y, a.x});
}

                                                                 
void rectFrame(MeshBuilder& m, const Frame& f, Rect r, float w, float z0, float z1,
               bool top = true) {
    m.block(f, {r.min, {r.min.x + w, r.max.y}}, z0, z1);
    m.block(f, {{r.max.x - w, r.min.y}, r.max}, z0, z1);
    m.block(f, {{r.min.x + w, r.min.y}, {r.max.x - w, r.min.y + w}}, z0, z1);
    if (top) m.block(f, {{r.min.x + w, r.max.y - w}, {r.max.x - w, r.max.y}}, z0, z1);
}

                                                                                       
void barGrid(MeshBuilder& m, const Frame& f, Rect r, int cols, int rows, float w, float z0,
             float z1) {
    for (int i = 1; i < cols; ++i) {
        const float x = r.min.x + r.w() * float(i) / float(cols);
        m.block(f, {{x - w * 0.5f, r.min.y}, {x + w * 0.5f, r.max.y}}, z0, z1);
    }
    for (int j = 1; j < rows; ++j) {
        const float y = r.min.y + r.h() * float(j) / float(rows);
        m.block(f, {{r.min.x, y - w * 0.5f}, {r.max.x, y + w * 0.5f}}, z0, z1 - 0.004f);
    }
}

                                                                                      
void arcBand(MeshBuilder& m, const Frame& f, glm::vec2 c, float r, float w, float z0, float z1) {
    for (int k = 0; k < kArcSegments; ++k) {
        const float t0 = kPi * float(k) / kArcSegments, t1 = kPi * float(k + 1) / kArcSegments;
        const glm::vec2 d0{std::cos(t0), std::sin(t0)}, d1{std::cos(t1), std::sin(t1)};
        const glm::vec2 o0 = c + r * d0, o1 = c + r * d1, i0 = c + (r - w) * d0,
                        i1 = c + (r - w) * d1;
        m.quad(f.at(o0.x, o0.y, z1), f.at(o1.x, o1.y, z1), f.at(i1.x, i1.y, z1),
               f.at(i0.x, i0.y, z1), o0, o1, i1, i0);
        const float s = (r - w) * (t1 - t0);
        m.quad(f.at(i0.x, i0.y, z1), f.at(i1.x, i1.y, z1), f.at(i1.x, i1.y, z0),
               f.at(i0.x, i0.y, z0), {0, 0}, {s, 0}, {s, z1 - z0}, {0, z1 - z0});
    }
}

                                                       
void frameAndBars(MeshBuilder& m, const Frame& f, Rect cell, Rect o, const WindowSpec& s,
                  bool arch) {
    const float zb = -s.depth, zf = zb + kBarOut, fw = s.frame;
    const Rect in = o.inset(fw);
    m.surface = s.frameSurface;
    switch (s.kind) {
        case WindowKind::Ribbon: {
            rectFrame(m, f, o, fw, zb, zf);
            const Repeat r = repeatAlong(o.w(), 1.4f);
            barGrid(m, f, o, r.count, 1, fw, zb, zf);
            return;
        }
        case WindowKind::CurtainWall: {                                                    
            const float fin = 0.16f;
            m.block(f, {{cell.min.x, cell.min.y}, {cell.min.x + fw * 0.5f, cell.max.y}}, zb, fin);
            m.block(f, {{cell.max.x - fw * 0.5f, cell.min.y}, cell.max}, zb, fin);
            m.block(f, {{o.min.x, o.min.y}, {o.max.x, o.min.y + fw}}, zb, zf);
            barGrid(m, f, o, s.cols, s.rows, fw * 0.6f, zb, zf);
            return;
        }
        case WindowKind::Storefront: {
            rectFrame(m, f, o, fw, zb, zf);
            // At street level the bottom reveal lies exactly in the pavement.
            // Cap the recess with a low metal threshold to prevent flickering.
            if (s.sill == 0.f && zf < 0.f)
                m.block(f, {o.min, {o.max.x, o.min.y + .014f}}, zf - .002f, .006f,
                        kFront | kTop | kLeft | kRight);
            const float transom = std::min(o.min.y + 2.4f, o.max.y - 0.4f);
            m.block(f, {{in.min.x, transom - fw * 0.5f}, {in.max.x, transom + fw * 0.5f}}, zb, zf);
            const Repeat r = repeatAlong(in.w(), 1.6f);
            barGrid(m, f, {in.min, {in.max.x, transom}}, r.count, 1, fw, zb, zf);
            barGrid(m, f, {{in.min.x, transom}, in.max}, r.count, 1, fw, zb, zf);
            const int door = s.door ? r.count / 2 : -1;
            for (int i = 0; i < r.count; ++i) {
                // Only a shared mullion needs half a frame on each side.
                // The outside panes already start inside the jambs.
                const float left = i == 0 ? in.min.x : in.min.x + r.step * float(i) + fw * .5f;
                const float right = i + 1 == r.count ? in.max.x : in.min.x + r.step * float(i + 1) - fw * .5f;
                const Rect pane{{left, in.min.y}, {right, transom}};
                if (i == door) {                                                     
                    rectFrame(m, f, pane, 0.1f, zb, zf + 0.01f);
                    m.block(f, {{pane.max.x - 0.2f, pane.min.y + 0.9f},
                                {pane.max.x - 0.16f, pane.min.y + 1.3f}}, zf, zf + 0.06f);
                } else {
                    m.block(f, {pane.min, {pane.max.x, pane.min.y + 0.4f}}, zb, zb + kGlassIn + 0.01f);
                }
            }
            return;
        }
        case WindowKind::RollUp: {
            m.block(f, {o.min, {o.min.x + fw, o.max.y}}, zb, zb + 0.1f);
            m.block(f, {{o.max.x - fw, o.min.y}, o.max}, zb, zb + 0.1f);
            const float hTop = std::min(o.max.y + 0.45f, cell.max.y);
            m.surface = kDarkAluminum;
            m.block(f, {{o.min.x - 0.1f, o.max.y}, {o.max.x + 0.1f, hTop}}, 0.0f, 0.3f);
            return;
        }
        default: break;
    }
    if (arch) {
        const float r = o.w() * 0.5f, spring = o.max.y - r;
        m.block(f, {o.min, {o.min.x + fw, spring}}, zb, zf);
        m.block(f, {{o.max.x - fw, o.min.y}, {o.max.x, spring}}, zb, zf);
        m.block(f, {{o.min.x + fw, o.min.y}, {o.max.x - fw, o.min.y + fw}}, zb, zf);
        arcBand(m, f, {o.centre().x, spring}, r, fw, zb, zf);
                                                                                 
        m.block(f, {{in.min.x, spring - fw * 0.5f}, {in.max.x, spring + fw * 0.5f}}, zb, zf);
        barGrid(m, f, {in.min, {in.max.x, spring}}, s.cols, s.rows, kMuntin, zb, zf - 0.01f);
        const float cx = o.centre().x;
        m.block(f, {{cx - kMuntin * 0.5f, spring}, {cx + kMuntin * 0.5f, o.max.y - fw}}, zb,
                zf - 0.01f);
        return;
    }
    rectFrame(m, f, o, fw, zb, zf);
    if (s.kind == WindowKind::Sash) {                                                
        const float mid = in.centre().y;
        m.block(f, {{in.min.x, mid - fw * 0.6f}, {in.max.x, mid + fw * 0.6f}}, zb, zf + 0.02f);
        barGrid(m, f, {in.min, {in.max.x, mid}}, s.cols, s.rows, kMuntin, zb, zf - 0.01f);
        barGrid(m, f, {{in.min.x, mid}, in.max}, s.cols, s.rows, kMuntin, zb, zf);
    } else {
        const float w = s.kind == WindowKind::Casement ? fw : kMuntin;
        barGrid(m, f, in, s.cols, s.rows, w, zb, zf - 0.01f);
    }
}

void trim(MeshBuilder& m, const Frame& f, Rect cell, Rect o, const WindowSpec& s, bool arch) {
    m.surface = s.trimSurface;
    if (s.sillTrim)
        m.block(f, {{o.min.x - 0.08f, o.min.y - 0.06f}, {o.max.x + 0.08f, o.min.y}}, -s.depth,
                0.07f);
    if (s.lintel) {
        const float top = std::min(o.max.y + 0.2f, cell.max.y);
        if (arch)             
            m.block(f, {{o.centre().x - 0.12f, o.max.y - 0.12f}, {o.centre().x + 0.12f, top}},
                    0.0f, 0.05f);
        else if (top > o.max.y)
            m.block(f, {{o.min.x - 0.1f, o.max.y}, {o.max.x + 0.1f, top}}, 0.0f, 0.05f);
    }
    if (s.shutters && !arch) {
        const float w = o.w() * 0.5f;
        const float l0 = std::max(o.min.x - 0.05f - w, cell.min.x);
        const float r1 = std::min(o.max.x + 0.05f + w, cell.max.x);
        const auto leaf=[&](float x0,float x1,bool left) {
            if (x1<=x0) return;
            m.surface={Material::TrimPaint,s.shutterTint};
            m.block(f,{{x0,o.min.y},{x1,o.max.y}},0,.035f);
            if (x1-x0<.227f || o.h()<.631f) return;
            // Keep the recessed panels on the shutter, clear of the glass.
            const float mid=o.centre().y;
            m.surface.tint*=.52f;
            m.face(f,{{x0+.051f,o.min.y+.072f},{x1-.051f,o.max.y-.072f}},.041f);
            m.surface.tint=s.shutterTint*.92f;
            m.face(f,{{x0+.067f,o.min.y+.094f},{x1-.067f,mid-.032f}},.047f);
            m.face(f,{{x0+.067f,mid+.043f},{x1-.067f,o.max.y-.094f}},.047f);
            m.surface={Material::Aluminum,{.089f,.106f,.118f}};
            const float strap=std::min(.224f,(x1-x0)*.62f);
            for (float y:{o.min.y+.192f,o.max.y-.192f})
                m.face(f,{{left ? x1-strap:x0,y-.021f},{left ? x1:x0+strap,y+.021f}},.054f);
        };
        leaf(l0,o.min.x-.05f,true);
        leaf(o.max.x+.05f,r1,false);
    }
}

}              

const char* windowKindName(WindowKind k) {
    constexpr std::array<const char*, kWindowKinds> kNames{
        "punched", "sash", "casement", "arched", "ribbon", "curtain wall", "storefront",
        "roll-up", "dormer", "bay"};
    return kNames[static_cast<std::size_t>(k)];
}

std::uint32_t windowId(std::uint64_t seed, Glass g) {
    const auto s = static_cast<std::uint32_t>(rng::mix64(seed)) & 0x0FFFFFFFu;
    return (s | 1u) | (std::uint32_t(g) << 28);
}

WindowSpec defaultWindow(WindowKind k) {
    WindowSpec s;
    s.kind = k;
    switch (k) {
        case WindowKind::Punched:
            s.cols = 2;
            s.frameSurface = kAluminum;
            s.trimSurface = kStone;
            s.lintel = s.sillTrim = true;
            break;
        case WindowKind::Sash:
        case WindowKind::Dormer:
            s.width = 0.95f, s.height = 1.75f, s.sill = 0.75f, s.depth = 0.1f, s.frame = 0.07f;
            s.cols = 3, s.rows = 2;
            s.lintel = s.sillTrim = s.shutters = true;
            if (k == WindowKind::Dormer) s.width = 0.8f, s.height = 1.1f, s.cols = 2, s.rows = 2;
            break;
        case WindowKind::Casement:
            s.width = 1.3f, s.height = 1.5f, s.frame = 0.07f, s.cols = 2, s.rows = 2;
            s.frameSurface = {Material::TrimPaint, {0.18f, 0.2f, 0.2f}};
            s.sillTrim = true;
            break;
        case WindowKind::Arched:
            s.width = 1.0f, s.height = 2.1f, s.sill = 0.7f, s.cols = 2, s.rows = 2;
            s.arch = s.lintel = s.sillTrim = true;
            s.trimSurface = kStone;
            break;
        case WindowKind::Ribbon:
            s.height = 1.2f, s.sill = 0.95f, s.depth = 0.08f, s.frame = 0.05f;
            s.frameSurface = kAluminum;
            s.glass = Glass::Office;
            s.glassTint = {0.85f, 0.95f, 0.92f};
            break;
        case WindowKind::CurtainWall:
            s.sill = 0.9f, s.depth = 0.05f, s.frame = 0.1f;
            s.frameSurface = kAluminum;
            s.glass = Glass::Curtain;
            s.glassTint = {0.55f, 0.75f, 0.85f};
            break;
        case WindowKind::Storefront:
            s.sill = 0.0f, s.height = 3.0f, s.depth = 0.15f, s.frame = 0.08f;
            s.frameSurface = kDarkAluminum;
            s.glass = Glass::Shop;
            break;
        case WindowKind::RollUp:
            s.width = 3.6f, s.height = 4.0f, s.sill = 0.0f, s.depth = 0.2f, s.frame = 0.1f;
            s.frameSurface = kDarkAluminum;
            break;
        case WindowKind::Bay:
            s.width = 0.9f, s.height = 1.7f, s.sill = 0.6f, s.cols = 1, s.rows = 1;
            s.sillTrim = true;
            break;
        case WindowKind::Count: break;
    }
    return s;
}

WindowSpec randomWindow(Rng& r, WindowKind k) {
    static constexpr std::array<glm::vec3, 5> kTrim{{{0.92f, 0.92f, 0.9f},
                                                     {0.12f, 0.12f, 0.13f},
                                                     {0.93f, 0.89f, 0.78f},
                                                     {0.16f, 0.27f, 0.2f},
                                                     {0.45f, 0.14f, 0.12f}}};
    WindowSpec s = defaultWindow(k);
    s.width *= r.uniform(0.85f, 1.15f);
    s.height *= r.uniform(0.9f, 1.1f);
    const glm::vec3 paint = r.pick(kTrim), shutter = r.pick(kTrim);
    if (s.frameSurface.material == Material::TrimPaint) s.frameSurface.tint = paint;
    if (s.trimSurface.material == Material::TrimPaint) s.trimSurface.tint = r.pick(kTrim);
    s.shutterTint = shutter;
    switch (k) {
        case WindowKind::Punched: s.cols = r.range(1, 2); break;
        case WindowKind::Sash: {
            constexpr std::array<glm::ivec2, 4> kGrids{{{1, 1}, {2, 1}, {3, 2}, {2, 2}}};
            const glm::ivec2 g = r.pick(kGrids);
            s.cols = g.x, s.rows = g.y;
            s.shutters = r.chance(0.5f);
            break;
        }
        case WindowKind::Casement: s.rows = r.range(1, 2); break;
        case WindowKind::Arched: s.rows = r.range(1, 3); break;
        case WindowKind::Ribbon: s.height = r.uniform(0.9f, 1.6f); break;
        case WindowKind::CurtainWall: {
            static constexpr std::array<glm::vec3, 4> kTints{{{0.55f, 0.75f, 0.85f},
                                                              {0.6f, 0.8f, 0.7f},
                                                              {0.7f, 0.7f, 0.72f},
                                                              {0.75f, 0.68f, 0.55f}}};
            s.glassTint = r.pick(kTints);
            s.cols = r.range(1, 2);
            break;
        }
        default: break;
    }
    return s;
}

WindowSpec defaultDoor() {
    WindowSpec s;
                                                                                              
    s.width = 1.1f, s.height = 2.4f, s.sill = 0.03f, s.depth = 0.18f, s.frame = 0.09f;
    s.door = s.lintel = true;
    s.frameSurface = {Material::TrimPaint, {0.2f, 0.3f, 0.45f}};
    return s;
}

Rect openingIn(Rect cell, const WindowSpec& s) {
    const float y0 = cell.min.y + s.sill;
    switch (s.kind) {
        case WindowKind::Ribbon:
            return {{cell.min.x, y0}, {cell.max.x, std::min(y0 + s.height, cell.max.y - 0.3f)}};
        case WindowKind::CurtainWall: return {{cell.min.x, y0}, cell.max};
        case WindowKind::Storefront:
            return {{cell.min.x + 0.3f, y0},
                    {cell.max.x - 0.3f, std::min(y0 + s.height, cell.max.y - 0.5f)}};
        default: {
            const float margin = s.kind == WindowKind::RollUp ? 0.5f : 0.25f;
            const float w = std::min(s.width, cell.w() - 0.3f), cx = cell.centre().x;
            return {{cx - w * 0.5f, y0}, {cx + w * 0.5f, std::min(y0 + s.height, cell.max.y - margin)}};
        }
    }
}

void addWindowModule(MeshBuilder& m, const Frame& f, Rect cell, const WindowSpec& s,
                     const Surface& wall, std::uint32_t id, int lod) {
    const Rect o = openingIn(cell, s);
    const bool arch = s.arch || s.kind == WindowKind::Arched;
    const bool rollUp = s.kind == WindowKind::RollUp;
    const auto outline = arch ? MeshBuilder::archOutline(o, kArcSegments) : corners(o);
    const float z = lod >= 1 ? kLod1Lift : -s.depth + kGlassIn;
    if (lod == 0) {
        m.surface = wall;
        if (arch) m.archedInset(f, cell, o, s.depth, kArcSegments);
        else m.insetFrame(f, cell, o, s.depth);
    }
    if (rollUp) {
        m.surface = {Material::CorrugatedSteel, {0.8f, 0.82f, 0.85f}};
        steelPanel(m, f, o, z);
    } else {
        m.surface = {Material::Glass, s.glassTint};
        m.windowId = id;
        glassPoly(m, f, outline, o, z);
        m.windowId = 0;
    }
    if (s.door && s.kind != WindowKind::Storefront) {                                                     
        m.surface = s.frameSurface;
        const Rect leaf{o.min, {o.max.x, o.min.y + 0.7f * o.h()}};
        if (lod >= 1) m.face(f, leaf, z + 0.005f);
        else {
            m.block(f, leaf, z, z + 0.04f);
            if (leaf.w()>.69f && leaf.h()>1.16f) {
                const auto paint=s.frameSurface;
                const float cx=leaf.centre().x;
                const float latch=leaf.max.x-.145f, y=leaf.min.y+.92f;
                for (int i=0;i<2;++i) {
                    const float x=i ? cx+.055f : leaf.min.x+.135f;
                    const float edge=i ? leaf.max.x-.135f : cx-.055f;
                    m.surface={paint.material,paint.tint*.56f};
                    m.face(f,{{x,leaf.min.y+.18f},{edge,leaf.max.y-.15f}},z+.043f);
                    m.surface={paint.material,paint.tint*1.08f};
                    m.block(f,{{x+.026f,leaf.min.y+.211f},{edge-.026f,leaf.max.y-.181f}},z+.042f,z+.056f);
                }
                m.surface={Material::Aluminum,{.69f,.49f,.25f}};
                m.block(f,{{latch-.03f,y-.09f},{latch+.03f,y+.05f}},z+.04f,z+.078f);
                m.block(f,{{latch-.126f,y},{latch+.019f,y+.025f}},z+.077f,z+.116f,kAllFaces);
            }
        }
    }
    if (lod >= 1) return;
    frameAndBars(m, f, cell, o, s, arch);
    trim(m, f, cell, o, s, arch);
}

}                  
