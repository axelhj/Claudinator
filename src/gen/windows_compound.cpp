                                                                                       
#include "gen/windows.hpp"

#include <algorithm>
#include <cmath>

namespace gen {

void addBay(MeshBuilder& m, const Frame& f, Rect cell, const WindowSpec& spec,
            const Surface& wall, const Surface& roof, std::uint32_t id, int lod) {
    const float wb = cell.w() - 0.4f;                                     
    const float p = std::min(0.75f, wb * 0.22f);                                      
    const float wf = wb - 2.0f * p, cx = cell.centre().x;
    if (lod == 0) {                                                      
        m.surface = wall;
        m.face(f, {cell.min, {cx - wb * 0.5f, cell.max.y}});
        m.face(f, {{cx + wb * 0.5f, cell.min.y}, cell.max});
    }
                                                                                 
    const glm::vec2 pts[4] = {{cx - wb * 0.5f, 0}, {cx - wf * 0.5f, p}, {cx + wf * 0.5f, p},
                              {cx + wb * 0.5f, 0}};
    WindowSpec ws = spec;
    ws.kind = spec.kind == WindowKind::Bay ? WindowKind::Sash : spec.kind;
    ws.shutters = false;
    for (int i = 0; i < 3; ++i) {
        const glm::vec3 a = f.at(pts[i].x, 0, pts[i].y), b = f.at(pts[i + 1].x, 0, pts[i + 1].y);
        Frame g;
        g.origin = a;
        g.right = glm::normalize(b - a);
        g.up = f.up;
        g.out = glm::cross(g.right, g.up);
        const float w = glm::length(b - a);
        const Rect fc{{0, cell.min.y}, {w, cell.max.y}};
        ws.width = std::min(spec.width, w - 0.3f);
        if (lod >= 1) {
            m.surface = wall;
            m.face(g, fc);
        }
        addWindowModule(m, g, fc, ws, wall, id ^ (std::uint32_t(i) << 4), lod);
        if (lod == 0) {
            m.surface = spec.trimSurface;                 
            m.block(g, {{-0.04f, cell.max.y - 0.25f}, {w + 0.04f, cell.max.y}}, 0.0f, 0.08f);
        }
    }
                                                                                            
                                                           
    m.surface = roof;
    const Frame top{f.at(0, cell.max.y, 0), f.right, -f.out, f.up};
    m.polygon(top, {{pts[0].x, -pts[0].y}, {pts[1].x, -pts[1].y}, {pts[2].x, -pts[2].y},
                    {pts[3].x, -pts[3].y}});
    { // Frames can start above street level even when the local sill is zero.
        m.surface = wall;
        const Frame bottom{f.at(0, cell.min.y, 0), f.right, f.out, -f.up};
        m.polygon(bottom, {pts[3], pts[2], pts[1], pts[0]});
    }
}

void addDormer(MeshBuilder& m, const Frame& f, float centre, float base, float back,
               const WindowSpec& spec, const Surface& wall, const Surface& roof,
               std::uint32_t id, int lod) {
    WindowSpec ws = spec;
    ws.kind = spec.kind == WindowKind::Dormer ? WindowKind::Sash : spec.kind;
    ws.sill = 0.25f;
    ws.shutters = false;
    const float w = ws.width + 0.7f, h = ws.sill + ws.height + 0.3f;
    const Rect cell{{centre - w * 0.5f, base}, {centre + w * 0.5f, base + h}};
    if (lod >= 1) {
        m.surface = wall;
        m.face(f, cell);
    }
    addWindowModule(m, f, cell, ws, wall, id, lod);
    m.surface = wall;
    m.block(f, cell, -back, 0.0f, kLeft | kRight);           
    const glm::vec3 p0 = f.at(cell.min.x, 0, -back), p1 = f.at(cell.max.x, 0, 0);
    const glm::vec2 lo = glm::min(glm::vec2(p0.x, p0.z), glm::vec2(p1.x, p1.z));
    const glm::vec2 hi = glm::max(glm::vec2(p0.x, p0.z), glm::vec2(p1.x, p1.z));
    m.surface = roof;
    m.gableRoof(lo, hi, base + h, w * 0.45f, std::abs(f.out.x) > 0.5f, 0.15f, &wall);
}

void buildWindowShowcase(std::vector<Vertex>& out, float zWall) {
    constexpr float kCol = 5.6f, kStorey = 3.5f;
    MeshBuilder m(out);
    const float x0 = -0.5f * kCol * kWindowKinds;
    const Frame f{{0, 0, zWall}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    const Surface walls[3] = {{Material::Brick},
                              {Material::Clapboard, {0.78f, 0.88f, 0.95f}},
                              {Material::Concrete}};
    const Surface roof{Material::Shingles};
    for (int k = 0; k < kWindowKinds; ++k) {
        const auto kind = static_cast<WindowKind>(k);
        WindowSpec s = defaultWindow(kind);
        s.door = kind == WindowKind::Storefront;
        const float cx0 = x0 + kCol * float(k);
        Surface wall = walls[k % 3];
        if (kind == WindowKind::CurtainWall) wall = {Material::Glass, {0.35f, 0.4f, 0.45f}};
        const int mods = kind == WindowKind::Storefront || kind == WindowKind::RollUp ? 1 : 2;
        for (int storey = 0; storey < 2; ++storey) {
            const float y0 = kStorey * float(storey);
            const std::uint32_t id = windowId(rng::hash(7, k, storey), s.glass);
            if (kind == WindowKind::Bay) {
                addBay(m, f, {{cx0, y0}, {cx0 + kCol, y0 + kStorey}}, s, wall, roof, id, 0);
                continue;
            }
            for (int i = 0; i < mods; ++i) {
                const float step = kCol / float(mods);
                const Rect cell{{cx0 + step * float(i), y0}, {cx0 + step * float(i + 1), y0 + kStorey}};
                if (kind == WindowKind::Dormer) {
                    m.surface = wall;
                    m.face(f, cell);
                } else {
                    addWindowModule(m, f, cell, s, wall, id ^ (std::uint32_t(i) << 8), 0);
                }
            }
        }
        if (kind == WindowKind::Dormer)
            addDormer(m, f, cx0 + kCol * 0.5f, 2.0f * kStorey, 0.6f, s, walls[1], roof,
                      windowId(rng::hash(7, k, 2), s.glass), 0);
    }
                                                                             
    m.surface = {Material::Concrete};
    m.block(f, {{x0, 0}, {-x0, 2.0f * kStorey}}, -0.6f, 0.0f, kBack | kTop | kLeft | kRight);
}

}                  
