#include "gen/signs.hpp"

#include "gen/road_mesh.hpp"
#include "plan.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>

namespace gen {

namespace {
constexpr std::uint64_t kSalt = 0x5167;
constexpr float kPost = 0.03f;  // half its width
}  // namespace

std::vector<SignSpot> signSpots(const town::Plan& plan, grid::CellCoord cell) {
    std::vector<SignSpot> out;
    const glm::dvec2 lo = grid::cellOrigin(cell) - 20.0, hi = grid::cellOrigin(cell) + grid::kCellSize + 20.0;
    const auto& roads = plan.roads().roads;
    for (std::size_t ri = 0; ri < roads.size(); ++ri) {
        const town::Road& road = roads[ri];
        if (road.kind == town::RoadKind::Highway || road.pts.size() < 2) continue;
        glm::dvec2 rlo(1e18), rhi(-1e18);
        for (const glm::dvec2& p : road.pts) rlo = glm::min(rlo, p), rhi = glm::max(rhi, p);
        if (rhi.x < lo.x || rlo.x > hi.x || rhi.y < lo.y || rlo.y > hi.y) continue;
        const std::size_t n = road.pts.size();
        std::vector<double> at(n, 0.0);
        for (std::size_t i = 1; i < n; ++i) at[i] = at[i - 1] + glm::length(road.pts[i] - road.pts[i - 1]);
        const double total = at.back();
        if (total < 40.0) continue;

        // Candidates (arc, side): sparse along it, alternating sides, and one before each end
        // for the traffic arriving there (on its right).
        struct Cand { double s; int side; std::uint64_t key; };
        std::vector<Cand> cands;
        const double first = 30.0 + double(rng::hash(plan.seed(), kSalt, ri) % 80);
        int k = 0;
        for (double s = first; s < total - 25.0; s += kSignSpacing, ++k) cands.push_back({s, k % 2 ? 1 : -1, std::uint64_t(k)});
        if (rng::hash(plan.seed(), kSalt, ri, 0xE0) % 100 < 35) cands.push_back({12.0, -1, 1000});
        if (rng::hash(plan.seed(), kSalt, ri, 0xE1) % 100 < 35) cands.push_back({total - 12.0, 1, 1001});

        const double offset = road.width * 0.5 + (road.sidewalk > 0.0 ? 0.45 : 1.3);
        for (const Cand& c : cands) {
            const std::size_t j = std::size_t(std::upper_bound(at.begin(), at.end(), c.s) - at.begin());
            const std::size_t i = std::clamp<std::size_t>(j, 1, n - 1);
            const glm::dvec2 a = road.pts[i - 1], b = road.pts[i];
            const double len = at[i] - at[i - 1];
            if (len < 1e-6) continue;
            const glm::dvec2 dir = (b - a) / len, right(-dir.y, dir.x);
            const glm::dvec2 on = a + dir * (c.s - at[i - 1]);
            const glm::dvec2 p = on + right * (offset * c.side);
            if (!(grid::cellAt(p.x, p.y) == cell)) continue;
            SignSpot s;
            s.pos = p;
            s.face = -dir * double(c.side);  // toward the traffic on that side, coming
            const double road0 = road.grade.empty() ? roadHeight(plan.island(), on) : road.gradeAt(c.s);
            s.base = road0 + (road.sidewalk > 0.0 ? kKerbHeight : 0.0);
            s.ground = plan.island().ground(p);
            const std::uint64_t h = rng::hash(plan.seed(), kSalt, ri, c.key, 0x51);
            s.kind = h % 3 == 0 ? kSymbolSign : kTextSign;
            s.seed = std::uint32_t(h >> 8) & 0x0FFFFFFFu;
            out.push_back(s);
        }
    }
    return out;
}

void addSigns(MeshBuilder& m, const town::Plan& plan, grid::CellCoord cell, int lod) {
    if (lod >= 2) return;
    const glm::dvec2 o = grid::cellOrigin(cell);
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    for (const SignSpot& s : signSpots(plan, cell)) {
        const glm::vec3 at(float(s.pos.x - o.x), float(s.base), float(s.pos.y - o.y));
        const glm::vec3 face(float(s.face.x), 0.0f, float(s.face.y)), right = glm::cross(-face, up);
        const glm::vec2 size = s.kind == kTextSign ? glm::vec2(0.6f, 0.75f) : glm::vec2(0.6f);
        const float bottom = float(std::min(s.base, s.ground)) - 0.3f, top = float(s.base) + kSignHeight + size.y;
        m.surface = {Material::Aluminum};
        m.box({at.x, (bottom + top) * 0.5f, at.z}, {kPost, (top - bottom) * 0.5f, kPost}, kAllFaces & ~kBottom);
        // The panel: a thin plate behind the face.
        const glm::vec3 c = at + face * (kPost + 0.025f) + up * (kSignHeight + size.y * 0.5f);
        const glm::vec3 p0 = c - right * (size.x * 0.5f) - up * (size.y * 0.5f);
        m.surface = {Material::Aluminum, {0.6f, 0.61f, 0.62f}};
        m.beam(p0, p0 + right * size.x, up * size.y, -face * 0.02f);
        const glm::vec3 q[4] = {p0, p0 + right * size.x, p0 + right * size.x + up * size.y, p0 + up * size.y};
        const glm::vec2 t[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
        for (const int i : {0, 1, 2, 0, 2, 3})
            m.vertices().push_back({q[i] + face * 0.002f, face, t[i], glm::vec3(1.0f), std::uint32_t(Material::Sign),
                                    s.kind | (s.seed << 4)});
    }
}

}  // namespace gen
