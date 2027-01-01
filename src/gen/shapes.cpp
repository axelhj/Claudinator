#include "gen/shapes.hpp"

#include <cmath>
#include <numbers>

namespace gen {

namespace {
constexpr float kTwoPi = 2.0f * std::numbers::pi_v<float>;
const Surface kTyre{Material::Rubber, {0.12f, 0.12f, 0.12f}};
}              

void push(Out& out, glm::vec3 p, glm::vec3 n, const Surface& s) {
    out.push_back({p, n, {p.z, p.y}, s.tint, std::uint32_t(s.material), 0});
}

                                                     
void tri(Out& out, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 inside, const Surface& s) {
    glm::vec3 n = glm::cross(b - a, c - a);
    if (glm::length(n) < 1e-9f) return;
    if (glm::dot(n, (a + b + c) / 3.0f - inside) < 0.0f) std::swap(b, c), n = -n;
    n = glm::normalize(n);
    for (const glm::vec3& p : {a, b, c}) push(out, p, n, s);
}

                                                                                   
void hexa(Out& out, const std::array<glm::vec3, 8>& c, const Surface& s) {
    glm::vec3 mid(0.0f);
    for (const glm::vec3& p : c) mid += p / 8.0f;
    constexpr int kFaces[6][4] = {{0, 1, 2, 3}, {4, 5, 6, 7}, {0, 1, 5, 4}, {1, 2, 6, 5}, {2, 3, 7, 6}, {3, 0, 4, 7}};
    for (const auto& f : kFaces) {
        tri(out, c[std::size_t(f[0])], c[std::size_t(f[1])], c[std::size_t(f[2])], mid, s);
        tri(out, c[std::size_t(f[0])], c[std::size_t(f[2])], c[std::size_t(f[3])], mid, s);
    }
}

                                                                                              
                                                                                           
void panel(Out& out, const Panel& p, const Surface& s, bool mirrored) {
    for (const float side : mirrored ? std::initializer_list<float>{1.0f, -1.0f} : std::initializer_list<float>{1.0f}) {
        const auto at = [&](glm::vec2 xy, float z, float t, float d) {
            return p.vertical ? glm::vec3(xy.x + d * t * 0.5f, xy.y, z) : glm::vec3(side * xy.x, xy.y + d * t * 0.5f, z);
        };
        hexa(out, {at(p.root, p.rootZ.x, p.rootT, -1), at(p.root, p.rootZ.y, p.rootT, -1), at(p.tip, p.tipZ.y, p.tipT, -1),
                   at(p.tip, p.tipZ.x, p.tipT, -1), at(p.root, p.rootZ.x, p.rootT, 1), at(p.root, p.rootZ.y, p.rootT, 1),
                   at(p.tip, p.tipZ.y, p.tipT, 1), at(p.tip, p.tipZ.x, p.tipT, 1)},
             s);
    }
}

                                     
void rod(Out& out, glm::vec3 a, glm::vec3 b, float w, const Surface& s) {
    const glm::vec3 d = glm::normalize(b - a);
    const glm::vec3 u = glm::normalize(glm::cross(d, std::abs(d.z) < 0.9f ? glm::vec3(0, 0, 1) : glm::vec3(1, 0, 0))) * w;
    const glm::vec3 v = glm::normalize(glm::cross(d, u)) * w;
    hexa(out, {a - u - v, a + u - v, a + u + v, a - u + v, b - u - v, b + u - v, b + u + v, b - u + v}, s);
}

                                                                        
void tube(Out& out, const std::vector<Ring>& rings, const Surface& s, int seg, const Canopy* canopy) {
    const auto vertical = [seg](const Ring& r, int i) {
        return i > seg / 2 && i < seg && r.belly > 0.f ? r.belly : r.ry;
    };
    const auto point = [&](const Ring& r, int i) {
        const float a = kTwoPi * float(i) / float(seg);
        return glm::vec3(r.cx + r.rx * std::cos(a), r.cy + vertical(r,i) * std::sin(a), r.z);
    };
    const auto normal = [&](std::size_t k, int i) {
        const Ring& r = rings[k];
        const float a = kTwoPi * float(i) / float(seg);
        const Ring& f = rings[k + 1 < rings.size() ? k + 1 : k];
        const Ring& b = rings[k > 0 ? k - 1 : k];
        const float ry = vertical(r,i);
        const float dz = f.z - b.z, dr = (f.rx + vertical(f,i)) - (b.rx + vertical(b,i));
        const float slope = std::abs(dz) > 1e-4f ? -0.5f * dr / dz : 0.0f;
        return glm::normalize(glm::vec3(std::cos(a) / r.rx, std::sin(a) / ry, slope / std::max(r.rx, ry)));
    };
    for (std::size_t k = 0; k + 1 < rings.size(); ++k)
        for (int i = 0; i < seg; ++i) {
            const glm::vec3 p[4] = {point(rings[k], i), point(rings[k], i + 1), point(rings[k + 1], i + 1), point(rings[k + 1], i)};
            const glm::vec3 n[4] = {normal(k, i), normal(k, i + 1), normal(k + 1, i + 1), normal(k + 1, i)};
            const glm::vec3 axis((rings[k].cx + rings[k+1].cx)*.5f, (rings[k].cy + rings[k+1].cy)*.5f,
                                 (rings[k].z + rings[k + 1].z) * 0.5f);
            const bool out_ = glm::dot(glm::cross(p[1] - p[0], p[2] - p[0]), (p[0] + p[2]) * 0.5f - axis) > 0.0f;
            const float middleY = (p[0].y + p[1].y + p[2].y + p[3].y) * 0.25f;
            const float sill = (rings[k].cy + rings[k + 1].cy) * 0.5f;
            const bool cabin = canopy && axis.z > canopy->from && axis.z < canopy->to;
            const float cabinFrame = canopy && canopy->cabin ? .24f * (rings[k].ry + rings[k + 1].ry) * .5f : 0.0f;
            const bool pane = cabin && middleY > sill + cabinFrame;
            for (const int j : out_ ? std::initializer_list<int>{0, 1, 2, 0, 2, 3} : std::initializer_list<int>{0, 2, 1, 0, 3, 2})
            {
                push(out, p[j], n[j], pane ? canopy->glass : s);
                if (pane) out.back().windowId = 1u;
            }
            // The jet cabins extend behind their aft windows. Cover the
            // complete opaque shell from inside, including the rear corners.
            if (canopy && canopy->cabin && !pane && axis.z>canopy->liningFrom && axis.z<canopy->to) {
                const Surface lining{Material::TrimPaint, s.tint * 0.62f};
                for (const int j : out_ ? std::initializer_list<int>{0, 2, 1, 0, 3, 2} : std::initializer_list<int>{0, 1, 2, 0, 2, 3})
                    push(out, p[j], -n[j], lining);
            }
        }
    if (canopy && canopy->cabin) {
        for (const auto& r : rings) {
            const bool rear = r.z == canopy->liningFrom;
            if (!rear && r.z != canopy->to) continue;
            const glm::vec3 centre(r.cx,r.cy,r.z);
            const Surface cowl{Material::TrimPaint,s.tint*.47f};
            for (int i=0; i<seg; ++i)
                tri(out,centre,point(r,i),point(r,i+1),centre+glm::vec3(0,0,rear ? -1 : 1),cowl);
            if (rear) continue;
            const auto brow = [&](int i) {
                const auto p = canopy->panel;
                const float x = std::cos(kTwoPi*float(i)/seg);
                return glm::vec3(p.x*x,p.y-.047f*x*x,p.z);
            };
            for (int i=0; i<seg/2 && canopy->panel.x>0; ++i) {
                const auto a=brow(i), b=brow(i+1), c=point(r,i+1), d=point(r,i);
                const Surface hood{Material::TrimPaint,{.12f,.135f,.15f}};
                const auto under = centre-glm::vec3(0,1,0);
                tri(out,a,b,c,under,hood);
                tri(out,c,d,a,under,hood);
                rod(out,c,d,.012f,hood);
                if (i==1 || i==seg/2-2) rod(out,a,d,.012f,cowl);
            }
        }
    }
    for (const std::size_t k : {std::size_t(0), rings.size() - 1}) {
        const Ring& r = rings[k];
        const glm::vec3 c(r.cx, r.cy, r.z), inside = c - glm::vec3(0, 0, k == 0 ? -1.0f : 1.0f);
        for (int i = 0; i < seg; ++i) tri(out, c, point(r, i), point(r, i + 1), inside, s);
    }
}

                                                                        
void wheel(Out& out, glm::vec3 c, float r, float w, int segments) {
    const std::size_t first = out.size();
    tube(out, {{-w, 0.0f, r, r}, {w, 0.0f, r, r}}, kTyre, segments);
    for (std::size_t i = first; i < out.size(); ++i) {                                
        const glm::vec3 p = out[i].pos, n = out[i].normal;
        out[i].pos = c + glm::vec3(p.z, p.y, -p.x);
        out[i].normal = {n.z, n.y, -n.x};
    }
}

}                  
