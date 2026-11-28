#include "gen/terrain_mesh.hpp"

#include "gen/city_ground.hpp"

#include <algorithm>
#include <array>
#include <limits>

namespace gen {
namespace {

constexpr std::array<int, 3> kQuads{32, 16, 8};
// Deep enough for the height error of a coarser neighbour (terraced cliffs need the most).
constexpr std::array<float, 3> kSkirt{3.0f, 10.0f, 30.0f};

// Emits a triangle wound so it faces `outward`.
void tri(std::vector<Vertex>& out, const Vertex& a, Vertex b, Vertex c, glm::vec3 outward) {
    if (glm::dot(glm::cross(b.pos - a.pos, c.pos - a.pos), outward) < 0.0f) std::swap(b, c);
    out.push_back(a);
    out.push_back(b);
    out.push_back(c);
}

}  // namespace

int terrainQuads(int lod) { return kQuads[std::size_t(std::clamp(lod, 0, 2))]; }
float skirtDepth(int lod) { return kSkirt[std::size_t(std::clamp(lod, 0, 2))]; }

void addTerrain(std::vector<Vertex>& out, const terrain::Island& island, grid::CellCoord cell,
                int lod, const CityGround* city) {
    // Coarse grids smooth cliffs away, so uv.x carries the slope 4 m across (as 1 - normal.y)
    // for the shader's rock; LOD0's own normals are fine enough.
    addTerrainPatch(out, island, grid::cellOrigin(cell), grid::kCellSize, terrainQuads(lod), skirtDepth(lod),
                    lod > 0 ? 4.0 : 0.0, city);
}

void addTerrainPatch(std::vector<Vertex>& out, const terrain::Island& island, glm::dvec2 origin, double size,
                     int n, float skirtDown, double fineStep, const CityGround* city) {
    const int m = n + 3;  // one ring outside the square for normals
    const double step = size / n;
    std::vector<double> h(std::size_t(m) * m);
    double top = -std::numeric_limits<double>::infinity();
    for (int j = 0; j < m; ++j)
        for (int i = 0; i < m; ++i) {
            const double g = island.ground(origin + glm::dvec2(i - 1, j - 1) * step);
            h[std::size_t(j) * m + i] = g;
            if (i >= 1 && j >= 1 && i <= n + 1 && j <= n + 1) top = std::max(top, g);
        }
    if (top < -kTerrainSkipDepth) return;

    // i, j in [-1, n + 1].
    const auto H = [&](int i, int j) { return h[std::size_t(j + 1) * m + std::size_t(i + 1)]; };
    std::vector<Vertex> verts(std::size_t(n + 1) * (n + 1));
    for (int j = 0; j <= n; ++j)
        for (int i = 0; i <= n; ++i) {
            const glm::vec3 normal = glm::normalize(glm::vec3(float(H(i - 1, j) - H(i + 1, j)),
                                                              float(2.0 * step),
                                                              float(H(i, j - 1) - H(i, j + 1))));
            const glm::vec3 pos(float(i * step), float(H(i, j)), float(j * step));
            float fine = 1.0f - normal.y;
            if (fineStep > 0.0) {
                const glm::dvec2 p = origin + glm::dvec2(i, j) * step;
                const auto g = [&](double dx, double dz) {
                    return island.ground(p + glm::dvec2(dx, dz) * fineStep);
                };
                fine = 1.0f - glm::normalize(glm::vec3(float(g(-1, 0) - g(1, 0)), float(2.0 * fineStep),
                                                       float(g(0, -1) - g(0, 1)))).y;
            }
            const float paved = city ? city->paved(origin + glm::dvec2(i, j) * step) : 0.0f;
            verts[std::size_t(j) * (n + 1) + i] = {pos, normal, {fine, paved}, glm::vec3(1.0f),
                                                  std::uint32_t(Material::Ground), 0};
        }
    const auto at = [&](int i, int j) -> const Vertex& {
        return verts[std::size_t(j) * (n + 1) + std::size_t(i)];
    };

    out.reserve(out.size() + std::size_t(n) * n * 6 + std::size_t(n) * 24);
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {  // counter-clockwise seen from above
            const Vertex &a = at(i, j), &b = at(i + 1, j), &c = at(i + 1, j + 1), &d = at(i, j + 1);
            out.insert(out.end(), {a, d, b, b, d, c});
        }

    // Skirts: a vertical strip under each edge, facing out of the cell, shaded like the
    // terrain above it.
    const float depth = skirtDown;
    const auto skirt = [&](auto edge, glm::vec3 outward) {
        for (int k = 0; k < n; ++k) {
            const Vertex &p = edge(k), &q = edge(k + 1);
            Vertex pd = p, qd = q;
            pd.pos.y -= depth;
            qd.pos.y -= depth;
            tri(out, p, q, qd, outward);
            tri(out, p, qd, pd, outward);
        }
    };
    skirt([&](int k) -> const Vertex& { return at(k, 0); }, {0, 0, -1});
    skirt([&](int k) -> const Vertex& { return at(k, n); }, {0, 0, 1});
    skirt([&](int k) -> const Vertex& { return at(0, k); }, {-1, 0, 0});
    skirt([&](int k) -> const Vertex& { return at(n, k); }, {1, 0, 0});
}

}  // namespace gen
