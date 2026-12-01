// Clip and drape convex polygons on the same triangles as addTerrainPatch.
#pragma once

#include "scene.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace gen::drape {

using P2 = glm::dvec2;

inline double cross(P2 a, P2 b) { return a.x * b.y - a.y * b.x; }

// The part of convex polygon `poly` on the inner side of a -> b (sign · cross >= 0).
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

struct Corner {
    P2 p;
    int i, j;
};

// Convex polygon `local` (cell-local, either winding) draped on the grid's triangles, `lift`
// above; vertex(p, y, n) makes each vertex.
template <typename Grid, typename F>
void polygon(std::vector<Vertex>& out, const Grid& g, const std::vector<P2>& local, double lift, F&& vertexAt) {
    P2 pl(1e9), ph(-1e9);
    for (const P2 p : local) pl = glm::min(pl, p), ph = glm::max(ph, p);
    const bool flip = cross(local[1] - local[0], local[2] - local[0]) > 0.0;
    const int qi0 = std::max(0, int(std::floor(pl.x / g.step))), qi1 = std::min(g.n - 1, int(std::floor(ph.x / g.step)));
    const int qj0 = std::max(0, int(std::floor(pl.y / g.step))), qj1 = std::min(g.n - 1, int(std::floor(ph.y / g.step)));
    for (int j = qj0; j <= qj1; ++j)
        for (int i = qi0; i <= qi1; ++i) {
            // The terrain's two triangles of this quad (see addTerrain).
            const Corner A{P2(i, j) * g.step, i, j}, B{P2(i + 1, j) * g.step, i + 1, j};
            const Corner C{P2(i + 1, j + 1) * g.step, i + 1, j + 1}, D{P2(i, j + 1) * g.step, i, j + 1};
            for (const auto& t : {std::array<Corner, 3>{A, D, B}, std::array<Corner, 3>{B, D, C}}) {
                const double s = cross(t[1].p - t[0].p, t[2].p - t[0].p);
                std::vector<P2> piece = local;
                for (int e = 0; e < 3 && piece.size() >= 3; ++e)
                    piece = clip(piece, t[std::size_t(e)].p, t[std::size_t((e + 1) % 3)].p, s);
                if (piece.size() < 3) continue;
                const auto vertex = [&](P2 p) {
                    const double w1 = cross(p - t[0].p, t[2].p - t[0].p) / s;
                    const double w2 = cross(t[1].p - t[0].p, p - t[0].p) / s, w0 = 1.0 - w1 - w2;
                    const double y = w0 * g.H(t[0].i, t[0].j) + w1 * g.H(t[1].i, t[1].j) + w2 * g.H(t[2].i, t[2].j) + lift;
                    const glm::vec3 n = glm::normalize(float(w0) * g.normal(t[0].i, t[0].j) +
                                                       float(w1) * g.normal(t[1].i, t[1].j) +
                                                       float(w2) * g.normal(t[2].i, t[2].j));
                    return vertexAt(p, y, n);
                };
                const Vertex v0 = vertex(piece[0]);
                for (std::size_t k = 1; k + 1 < piece.size(); ++k) {
                    const Vertex v1 = vertex(piece[k]), v2 = vertex(piece[k + 1]);
                    if (flip) out.insert(out.end(), {v0, v2, v1});
                    else out.insert(out.end(), {v0, v1, v2});
                }
            }
        }
}

}  // namespace gen::drape
