                                                                           
#pragma once

#include "gen/terrain_mesh.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include <type_traits>

namespace gen::drape {

using P2 = glm::dvec2;

inline double cross(P2 a, P2 b) { return a.x * b.y - a.y * b.x; }

                                                                                     
inline std::vector<P2> clip(const std::vector<P2>& poly, P2 a, P2 b, double sign) {
    std::vector<P2> out;
    for (std::size_t i = 0; i < poly.size(); ++i) {
        const P2 p = poly[i], q = poly[(i + 1) % poly.size()];
        const double dp = sign * cross(b - a, p - a), dq = sign * cross(b - a, q - a);
        if (dp >= 0.0) out.push_back(p);
        if ((dp >= 0.0) != (dq >= 0.0)) out.push_back(p + (q - p) * (dp / (dp - dq)));
    }
    return out;
}

                                                                                             
                                            
struct Sample {
    P2 point;
    double ground;
    Vertex top;
};

template <typename F, typename Edge = std::nullptr_t>
void polygon(std::vector<Vertex>& out, const TerrainSurface& g, const std::vector<P2>& local, double lift,
             F&& vertexAt, Edge edge = nullptr) {
    if (g.quadOffsets.empty()) return;
    P2 pl(1e9), ph(-1e9);
    for (const P2 p : local) pl = glm::min(pl, p), ph = glm::max(ph, p);
    const bool flip = cross(local[1] - local[0], local[2] - local[0]) > 0.0;
    const int qi0 = std::max(0, int(std::floor(pl.x / g.step))), qi1 = std::min(g.n - 1, int(std::floor(ph.x / g.step)));
    const int qj0 = std::max(0, int(std::floor(pl.y / g.step))), qj1 = std::min(g.n - 1, int(std::floor(ph.y / g.step)));
    for (int j = qj0; j <= qj1; ++j)
        for (int i = qi0; i <= qi1; ++i) {
            const auto quad = std::size_t(j * g.n + i);
            for (auto k = g.quadOffsets[quad]; k < g.quadOffsets[quad + 1]; k += 3) {
                const std::array<Vertex, 3> t{g.vertices[k], g.vertices[k + 1], g.vertices[k + 2]};
                const auto xz = [](const Vertex& v) { return P2(v.pos.x, v.pos.z); };
                const std::array<P2, 3> x{xz(t[0]), xz(t[1]), xz(t[2])};
                const double s = cross(x[1] - x[0], x[2] - x[0]);
                std::vector<P2> piece = local;
                for (int e = 0; e < 3 && piece.size() >= 3; ++e)
                    piece = clip(piece, x[std::size_t(e)], x[std::size_t((e + 1) % 3)], s);
                if (piece.size() < 3) continue;
                const auto vertex = [&](P2 p) {
                    const double w1 = cross(p - x[0], x[2] - x[0]) / s;
                    const double w2 = cross(x[1] - x[0], p - x[0]) / s, w0 = 1.0 - w1 - w2;
                    const double y = w0 * t[0].pos.y + w1 * t[1].pos.y + w2 * t[2].pos.y + lift;
                    const glm::vec3 n = glm::normalize(float(w0) * t[0].normal +
                                                       float(w1) * t[1].normal + float(w2) * t[2].normal);
                    return Sample{p,y-lift,vertexAt(p,y,n)};
                };
                const auto visit = [&](const Sample& a, const Sample& b) {
                    if constexpr (!std::is_same_v<Edge,std::nullptr_t>) {
                        if (flip) edge(b,a);
                        else edge(a,b);
                    }
                };
                const auto first = vertex(piece[0]);
                auto prev = vertex(piece[1]);
                visit(first,prev);
                for (std::size_t p = 2; p < piece.size(); ++p) {
                    const auto next = vertex(piece[p]);
                    // A point exactly on a terrain edge can survive both
                    // sides of a clip, or round to its neighbour on upload.
                    const auto a=xz(first.top),b=xz(prev.top),c=xz(next.top);
                    if (std::abs(cross(b-a,c-a))>=1e-7) {
                        if (flip) out.insert(out.end(), {first.top, next.top, prev.top});
                        else out.insert(out.end(), {first.top, prev.top, next.top});
                    }
                    visit(prev,next);
                    prev = next;
                }
                visit(prev,first);
            }
        }
}

}                         
