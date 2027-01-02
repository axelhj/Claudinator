#include "mesh.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace {

constexpr float kPi = 3.14159265f;

                                                                                                
                                                                  
glm::vec2 planarUv(glm::vec3 p, glm::vec3 o, glm::vec3 n, glm::vec3 e) {
    e = glm::normalize(e - n * glm::dot(e, n));
    glm::vec3 s = glm::cross(n, e);
    if (s.y < 0.0f) s = -s;
    return {glm::dot(p - o, e), glm::dot(p - o, s)};
}

}              

std::array<Wall, 4> footprintWalls(glm::vec2 min, glm::vec2 max, float y) {
    const glm::vec3 up{0, 1, 0};
    const float w = max.x - min.x, d = max.y - min.y;
    return {{
        {{{min.x, y, max.y}, {1, 0, 0}, up, {0, 0, 1}}, w},
        {{{max.x, y, max.y}, {0, 0, -1}, up, {1, 0, 0}}, d},
        {{{max.x, y, min.y}, {-1, 0, 0}, up, {0, 0, -1}}, w},
        {{{min.x, y, min.y}, {0, 0, 1}, up, {-1, 0, 0}}, d},
    }};
}

Repeat repeatAlong(float length, float pitch) {
    const int n = std::max(1, int(std::lround(length / pitch)));
    return {n, length / float(n)};
}

void MeshBuilder::push(glm::vec3 p, glm::vec3 n, glm::vec2 uv) {
    out_.push_back({p, n, uv, surface.tint, static_cast<std::uint32_t>(surface.material), windowId});
}

void MeshBuilder::tri(glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec2 ta, glm::vec2 tb,
                      glm::vec2 tc) {
    const glm::vec3 x = glm::cross(b - a, c - a);
    const float len = glm::length(x);
    if (len < 1e-6f) return;                                             
                                                                                          
    const auto near = [](glm::vec3 p, glm::vec3 q) { return glm::dot(p - q, p - q) < 1e-10f; };
    if (near(a, b) || near(b, c) || near(c, a)) return;
    const glm::vec3 n = x / len;
    push(a, n, ta);
    push(b, n, tb);
    push(c, n, tc);
}

void MeshBuilder::quad(glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec2 ta,
                       glm::vec2 tb, glm::vec2 tc, glm::vec2 td) {
    tri(a, b, c, ta, tb, tc);
    tri(a, c, d, ta, tc, td);
}

void MeshBuilder::quad(glm::vec3 c, glm::vec3 u, glm::vec3 v) {
    const float lu = 2.0f * glm::length(u), lv = 2.0f * glm::length(v);
    quad(c - u - v, c + u - v, c + u + v, c - u + v, {0, 0}, {lu, 0}, {lu, lv}, {0, lv});
}

void MeshBuilder::box(glm::vec3 c, glm::vec3 h, unsigned faces) {
    block(Frame{}, {{c.x - h.x, c.y - h.y}, {c.x + h.x, c.y + h.y}}, c.z - h.z, c.z + h.z, faces);
}

void MeshBuilder::face(const Frame& f, Rect r, float z) {
    const glm::vec2 a = r.min, b = r.max;
    if (r.w() <= 0.0f || r.h() <= 0.0f) return;
    quad(f.at(a.x, a.y, z), f.at(b.x, a.y, z), f.at(b.x, b.y, z), f.at(a.x, b.y, z), a,
         {b.x, a.y}, b, {a.x, b.y});
}

void MeshBuilder::polygon(const Frame& f, const std::vector<glm::vec2>& pts, float z) {
    for (std::size_t i = 1; i + 1 < pts.size(); ++i)
        tri(f.at(pts[0].x, pts[0].y, z), f.at(pts[i].x, pts[i].y, z),
            f.at(pts[i + 1].x, pts[i + 1].y, z), pts[0], pts[i], pts[i + 1]);
}

void MeshBuilder::block(const Frame& f, Rect r, float z0, float z1, unsigned faces) {
    const glm::vec2 a = r.min, b = r.max;
    auto P = [&](float x, float y, float z) { return f.at(x, y, z); };
    const float dz = z1 - z0;
    if (faces & kFront) face(f, r, z1);
    if (faces & kBack)
        quad(P(b.x, a.y, z0), P(a.x, a.y, z0), P(a.x, b.y, z0), P(b.x, b.y, z0), {-b.x, a.y},
             {-a.x, a.y}, {-a.x, b.y}, {-b.x, b.y});
    if (faces & kRight)
        quad(P(b.x, a.y, z1), P(b.x, a.y, z0), P(b.x, b.y, z0), P(b.x, b.y, z1), {0, a.y},
             {dz, a.y}, {dz, b.y}, {0, b.y});
    if (faces & kLeft)
        quad(P(a.x, a.y, z0), P(a.x, a.y, z1), P(a.x, b.y, z1), P(a.x, b.y, z0), {0, a.y},
             {dz, a.y}, {dz, b.y}, {0, b.y});
    if (faces & kTop)
        quad(P(a.x, b.y, z1), P(b.x, b.y, z1), P(b.x, b.y, z0), P(a.x, b.y, z0), {a.x, 0},
             {b.x, 0}, {b.x, dz}, {a.x, dz});
    if (faces & kBottom)
        quad(P(a.x, a.y, z0), P(b.x, a.y, z0), P(b.x, a.y, z1), P(a.x, a.y, z1), {a.x, 0},
             {b.x, 0}, {b.x, dz}, {a.x, dz});
}

namespace {

                                                                                                
                                                             
void reveal(MeshBuilder& m, const Frame& f, const std::vector<glm::vec2>& outline, float depth) {
    float along = 0.0f;
    for (std::size_t i = 0; i < outline.size(); ++i) {
        const glm::vec2 p = outline[i], q = outline[(i + 1) % outline.size()];
        const float len = glm::length(q - p);
        m.quad(f.at(p.x, p.y, 0), f.at(q.x, q.y, 0), f.at(q.x, q.y, -depth),
               f.at(p.x, p.y, -depth), {along, 0}, {along + len, 0}, {along + len, depth},
               {along, depth});
        along += len;
    }
}

}              

void MeshBuilder::insetFrame(const Frame& f, Rect o, Rect h, float depth) {
    face(f, {o.min, {o.max.x, h.min.y}}, 0.0f);                        
    face(f, {{o.min.x, h.max.y}, o.max}, 0.0f);                        
    face(f, {{o.min.x, h.min.y}, {h.min.x, h.max.y}}, 0.0f);          
    face(f, {{h.max.x, h.min.y}, {o.max.x, h.max.y}}, 0.0f);           
    if (depth > 0.0f)
        reveal(*this, f, {h.min, {h.max.x, h.min.y}, h.max, {h.min.x, h.max.y}}, depth);
}

std::vector<glm::vec2> MeshBuilder::archOutline(Rect h, int segments) {
    const float r = h.w() * 0.5f, cx = h.centre().x, spring = h.max.y - r;
    std::vector<glm::vec2> pts{h.min, {h.max.x, h.min.y}};
    for (int k = 0; k <= segments; ++k) {
        const float t = kPi * float(k) / float(segments);
        pts.push_back({cx + r * std::cos(t), spring + r * std::sin(t)});
    }
    return pts;
}

void MeshBuilder::archedInset(const Frame& f, Rect o, Rect h, float depth, int segments) {
    face(f, {o.min, {o.max.x, h.min.y}}, 0.0f);                       
    face(f, {{o.min.x, h.min.y}, {h.min.x, o.max.y}}, 0.0f);                      
    face(f, {{h.max.x, h.min.y}, {o.max.x, o.max.y}}, 0.0f);                       
    face(f, {{h.min.x, h.max.y}, {h.max.x, o.max.y}}, 0.0f);                    
                                                                                
    const std::vector<glm::vec2> pts = archOutline(h, segments);
    for (int k = 0; k < segments; ++k) {
        const glm::vec2 a = pts[2 + k], b = pts[3 + k];                    
        const float y = h.max.y;
        quad(f.at(a.x, a.y), f.at(a.x, y), f.at(b.x, y), f.at(b.x, b.y), a, {a.x, y}, {b.x, y}, b);
    }
    if (depth > 0.0f) reveal(*this, f, pts, depth);
}

                                                                                               
namespace {
constexpr float kFascia = 0.16f, kRake = 0.18f, kBoardThick = 0.04f, kBoardLift = 0.03f;
}

void MeshBuilder::gableRoof(glm::vec2 min, glm::vec2 max, float y, float rise, bool alongX,
                            float overhang, const Surface* gable) {
                                                                                              
    Frame f;
    glm::vec2 lo = min, hi = max;
    if (!alongX) {
        f = {{0, 0, 0}, {0, 0, -1}, {0, 1, 0}, {1, 0, 0}};                    
        lo = {-max.y, min.x};
        hi = {-min.y, max.x};
    }
    const float z0 = lo.y - overhang, z1 = hi.y + overhang, zc = (lo.y + hi.y) * 0.5f;
    const float x0 = lo.x, x1 = hi.x, top = y + rise;
    auto P = [&](float x, float yy, float z) { return f.at(x, yy, z); };
    const glm::vec3 a0 = P(x0, y, z0), a1 = P(x1, y, z0), b0 = P(x0, y, z1), b1 = P(x1, y, z1);
    const glm::vec3 r0 = P(x0, top, zc), r1 = P(x1, top, zc);
    const float slope = std::hypot(zc - z0, rise), len = x1 - x0;
    quad(a1, a0, r0, r1, {0, 0}, {len, 0}, {len, slope}, {0, slope});              
    quad(b0, b1, r1, r0, {0, 0}, {len, 0}, {len, slope}, {0, slope});              
    const Surface roof = surface;
    if (roofTrim) surface = *roofTrim;
    quad(a0, a1, b1, b0, {x0, z0}, {x1, z0}, {x1, z1}, {x0, z1});                           
    surface = gable ? *gable : roof;
    tri(a0, b0, r0, {z0, y}, {z1, y}, {zc, top});            
    tri(b1, a1, r1, {z1, y}, {z0, y}, {zc, top});            
    if (roofTrim) {
        surface = *roofTrim;
        const glm::vec3 lift = f.up * kBoardLift;
        beam(a0 + lift, a1 + lift, -f.up * kFascia, -f.out * kBoardThick);
        beam(b0 + lift, b1 + lift, -f.up * kFascia, f.out * kBoardThick);
        for (const auto& [e0, top0, side] : {std::tuple{a0, r0, -1.0f}, {b0, r0, -1.0f}, {a1, r1, 1.0f}, {b1, r1, 1.0f}}) {
            glm::vec3 down = glm::normalize(glm::cross(f.right, top0 - e0));
            if (down.y > 0.0f) down = -down;
            beam(e0 + lift, top0 + lift, down * kRake, f.right * (side * kBoardThick));
        }
    }
    surface = roof;
}

void MeshBuilder::beam(glm::vec3 a, glm::vec3 b, glm::vec3 u, glm::vec3 v) {
    const glm::vec3 c = (a + b) * 0.5f + (u + v) * 0.5f;
    const glm::vec3 s[4] = {glm::vec3(0.0f), u, u + v, v};
    const auto face = [&](glm::vec3 p0, glm::vec3 p1, glm::vec3 p2, glm::vec3 p3) {
        if (glm::dot(glm::cross(p1 - p0, p2 - p0), (p0 + p2) * 0.5f - c) < 0.0f) std::swap(p1, p3);
        const float l1 = glm::length(p1 - p0), l3 = glm::length(p3 - p0);
        quad(p0, p1, p2, p3, {0, 0}, {l1, 0}, {l1, l3}, {0, l3});
    };
    for (int i = 0; i < 4; ++i) face(a + s[i], b + s[i], b + s[(i + 1) % 4], a + s[(i + 1) % 4]);
    face(a, a + s[1], a + s[2], a + s[3]);
    face(b, b + s[1], b + s[2], b + s[3]);
}

void MeshBuilder::hipRoof(glm::vec2 min, glm::vec2 max, float y, float rise, float overhang) {
    const glm::vec2 a = min - overhang, b = max + overhang;
    const glm::vec2 c = (a + b) * 0.5f;
    const float hw = (b.x - a.x) * 0.5f, hd = (b.y - a.y) * 0.5f, top = y + rise;
                                                                                   
    glm::vec3 r0, r1;
    if (hw >= hd) {
        r0 = {a.x + hd, top, c.y};
        r1 = {b.x - hd, top, c.y};
    } else {
        r0 = {c.x, top, a.y + hw};
        r1 = {c.x, top, b.y - hw};
    }
    const glm::vec3 p00{a.x, y, a.y}, p10{b.x, y, a.y}, p11{b.x, y, b.y}, p01{a.x, y, b.y};
                                                                                             
                                                                                            
    auto slope = [&](glm::vec3 e0, glm::vec3 e1, glm::vec3 q1, glm::vec3 q0) {
        glm::vec3 n = glm::normalize(glm::cross(e1 - e0, (q0 + q1) * 0.5f - e0));
        if (n.y < 0.0f) {
            std::swap(e0, e1);
            std::swap(q0, q1);
            n = -n;
        }
        auto uv = [&](glm::vec3 p) { return planarUv(p, e0, n, e1 - e0); };
        quad(e0, e1, q1, q0, uv(e0), uv(e1), uv(q1), uv(q0));
    };
    const bool alongX = hw >= hd;
    slope(p00, p10, alongX ? r1 : r0, r0);       
    slope(p10, p11, r1, alongX ? r1 : r0);       
    slope(p11, p01, alongX ? r0 : r1, r1);       
    slope(p01, p00, r0, alongX ? r0 : r1);       
    const Surface roof = surface;
    if (roofTrim) surface = *roofTrim;
    quad(p00, p10, p11, p01, {a.x, a.y}, {b.x, a.y}, {b.x, b.y}, {a.x, b.y});           
    if (roofTrim) {                                
        const glm::vec3 lift(0.0f, kBoardLift, 0.0f), down(0.0f, -kFascia, 0.0f);
        beam(p00 + lift, p10 + lift, down, {0.0f, 0.0f, -kBoardThick});
        beam(p10 + lift, p11 + lift, down, {kBoardThick, 0.0f, 0.0f});
        beam(p11 + lift, p01 + lift, down, {0.0f, 0.0f, kBoardThick});
        beam(p01 + lift, p00 + lift, down, {-kBoardThick, 0.0f, 0.0f});
        surface = roof;
    }
}

void MeshBuilder::cylinder(glm::vec3 base, float r, float h, int segments, bool caps) {
    const glm::vec3 up{0, 1, 0};
    auto dir = [&](int i) {
        const float t = 2.0f * kPi * float(i) / float(segments);
        return glm::vec3(std::cos(t), 0.0f, -std::sin(t));                                   
    };
    for (int i = 0; i < segments; ++i) {
        const glm::vec3 d0 = dir(i), d1 = dir(i + 1);
        const float u0 = r * 2.0f * kPi * float(i) / float(segments);
        const float u1 = r * 2.0f * kPi * float(i + 1) / float(segments);
        const glm::vec3 p0 = base + r * d0, p1 = base + r * d1;
        push(p0, d0, {u0, 0});
        push(p1, d1, {u1, 0});
        push(p1 + h * up, d1, {u1, h});
        push(p0, d0, {u0, 0});
        push(p1 + h * up, d1, {u1, h});
        push(p0 + h * up, d0, {u0, h});
        if (!caps) continue;
        const glm::vec3 t = base + h * up;
        tri(t, t + r * d0, t + r * d1, {0, 0}, {r * d0.x, r * d0.z}, {r * d1.x, r * d1.z});
        tri(base, base + r * d1, base + r * d0, {0, 0}, {r * d1.x, r * d1.z},
            {r * d0.x, r * d0.z});
    }
}

void MeshBuilder::cone(glm::vec3 base, float r, float h, int segments, bool cap) {
    const glm::vec3 apex = base + glm::vec3(0, h, 0);
    const float slant = std::hypot(r, h);
    for (int i = 0; i < segments; ++i) {
        const float t0 = 2.0f * kPi * float(i) / float(segments);
        const float t1 = 2.0f * kPi * float(i + 1) / float(segments), tm = 0.5f * (t0 + t1);
        auto ring = [&](float t) { return glm::vec3(std::cos(t), 0.0f, -std::sin(t)); };
        auto normal = [&](float t) { return glm::normalize(ring(t) * h + glm::vec3(0, r, 0)); };
        const glm::vec3 p0 = base + r * ring(t0), p1 = base + r * ring(t1);
        push(p0, normal(t0), {r * t0, 0});
        push(p1, normal(t1), {r * t1, 0});
        push(apex, normal(tm), {r * tm, slant});
        if (cap)
            tri(base, p1, p0, {0, 0}, {p1.x - base.x, p1.z - base.z},
                {p0.x - base.x, p0.z - base.z});
    }
}

void MeshBuilder::trimBand(glm::vec2 min, glm::vec2 max, float y0, float y1, float depth) {

    const glm::vec2 c = (min + max) * .5f, h = (max - min) * .5f;
    const float y = (y0 + y1) * .5f, half = (y1 - y0) * .5f, d = depth * .5f;
    for (const float side : {-1.f, 1.f}) {
        box({c.x, y, c.y + side * (h.y + d)}, {h.x + depth, half, d},
            kTop | kBottom | kLeft | kRight | (side > 0 ? kFront : kBack));
        box({c.x + side * (h.x + d), y, c.y}, {d, half, h.y},
            kTop | kBottom | kRight | kLeft);
        quad({c.x, y, c.y + side * h.y}, {-side * h.x, 0, 0}, {0, half, 0});
    }
}

namespace {

Vertex vert(glm::vec3 p, glm::vec3 n, glm::vec2 uv, const Surface& s) {
    return {p, n, uv, s.tint, static_cast<std::uint32_t>(s.material), 0};
}

}

void addQuad(std::vector<Vertex>& out, glm::vec3 c, glm::vec3 u, glm::vec3 v, const Surface& s) {
    const glm::vec3 n = glm::normalize(glm::cross(u, v));
    const glm::vec3 p[4] = {c - u - v, c + u - v, c + u + v, c - u + v};
    const float lu = 2.0f * glm::length(u), lv = 2.0f * glm::length(v);
    const glm::vec2 uv[4] = {{0, 0}, {lu, 0}, {lu, lv}, {0, lv}};
    for (int i : {0, 1, 2, 0, 2, 3}) out.push_back(vert(p[i], n, uv[i], s));
}

void addBox(std::vector<Vertex>& out, glm::vec3 c, glm::vec3 h, const Surface& s, bool bottom) {
    const glm::vec3 x{h.x, 0, 0}, y{0, h.y, 0}, z{0, 0, h.z};
    addQuad(out, c + x, -z, y, s);
    addQuad(out, c - x, z, y, s);
    addQuad(out, c + y, z, x, s);
    if (bottom) addQuad(out, c - y, x, z, s);
    addQuad(out, c + z, x, y, s);
    addQuad(out, c - z, -x, y, s);
}
