// Rounded sidewalk corners at junctions. At every junction vertex the cell owns (a point
// shared by two or more roads), the arms are sorted by angle; between two neighbouring arms of
// different roads that both have sidewalks, the corner is filled: sidewalk from where each
// straight sidewalk was cut (sidewalkRuns) to the outer corner, a curved kerb on an arc tangent
// to both kerb lines, and asphalt between the arc and the kerb lines' corner.
#include "gen/road_parts.hpp"

#include <algorithm>
#include <array>
#include <map>

namespace gen::roadparts {
namespace {

constexpr double kMaxCut = 25.0;  // m from the junction; a sidewalk cut further is no corner

struct Arm {
    const town::Road* road;
    std::size_t seg;  // the road's segment along the arm
    bool forward;     // the arm runs pts[seg] -> pts[seg + 1]
    glm::dvec2 d;     // unit, away from the junction
    double angle;
};

// Distance from the junction to where the arm's sidewalk on road side s starts; -1 if none.
double cutOf(const Near& near, const Arm& a, double s) {
    const auto runs = sidewalkRuns(near, *a.road, a.seg, s);
    if (runs.empty()) return -1.0;
    const double len = glm::length(a.road->pts[a.seg + 1] - a.road->pts[a.seg]);
    return a.forward ? runs.front().first : len - runs.back().second;
}

// Where p + d t meets q + e u (not parallel).
glm::dvec2 lineCross(glm::dvec2 p, glm::dvec2 d, glm::dvec2 q, glm::dvec2 e) {
    const glm::dvec2 w = q - p;
    return p + d * ((w.x * e.y - w.y * e.x) / (d.x * e.y - d.y * e.x));
}

// A triangle turned to face up; slivers are skipped.
void upTri(Ctx& c, glm::vec3 a, glm::vec3 b, glm::vec3 d, glm::vec2 ta, glm::vec2 tb, glm::vec2 td) {
    const float y = glm::cross(b - a, d - a).y;
    if (std::abs(y) < 1e-5f) return;
    if (y > 0.0f) c.m.tri(a, b, d, ta, tb, td);
    else c.m.tri(a, d, b, ta, td, tb);
}

// A vertical wall p0-p1 from y00/y10 up to y01/y11, facing away from `away`.
void wall(Ctx& c, glm::dvec2 p0, glm::dvec2 p1, double y00, double y01, double y10, double y11,
          glm::dvec2 away) {
    const glm::dvec2 e = p1 - p0;
    const double len = glm::length(e);
    if (len < 1e-3) return;
    glm::dvec2 n(e.y, -e.x);
    if (glm::dot(n, away - (p0 + p1) * 0.5) > 0.0) n = -n;
    c.quad(c.local(p0, y00), c.local(p1, y10), c.local(p1, y11), c.local(p0, y01), {0, 0},
           {float(len), 0}, {float(len), 1}, {0, 1}, {float(n.x), 0.0f, float(n.y)});
}

// The corner between arm A and arm B, B counter-clockwise of A (on A's left, A on B's right).
void corner(Ctx& c, const Near& near, glm::dvec2 j, const Arm& A, const Arm& B) {
    const double hwA = A.road->width * 0.5, hwB = B.road->width * 0.5;
    const double swA = A.road->sidewalk, swB = B.road->sidewalk;
    const glm::dvec2 nA(-A.d.y, A.d.x), nB(B.d.y, -B.d.x);  // towards the corner
    const double cutA = cutOf(near, A, A.forward ? 1.0 : -1.0);
    const double cutB = cutOf(near, B, B.forward ? -1.0 : 1.0);
    if (cutA < 0.0 || cutB < 0.0 || cutA > kMaxCut || cutB > kMaxCut) return;

    // The largest of a few kerb radii whose tangent points come before both cuts.
    glm::dvec2 centre{0.0};
    double tA = 0.0, tB = 0.0, radius = 0.0;
    for (const double f : {1.0, 0.6, 0.3}) {
        const double r = (std::min(swA, swB) + 0.5) * f;
        const glm::dvec2 ctr = lineCross(j + nA * (hwA + r), A.d, j + nB * (hwB + r), B.d);
        const double a = glm::dot(ctr - j, A.d), b = glm::dot(ctr - j, B.d);
        if (a <= cutA && b <= cutB) {
            centre = ctr, tA = a, tB = b, radius = r;
            break;
        }
    }
    if (radius <= 0.0) return;

    const glm::dvec2 kerbCorner = lineCross(j + nA * hwA, A.d, j + nB * hwB, B.d);
    const glm::dvec2 outer = lineCross(j + nA * (hwA + swA), A.d, j + nB * (hwB + swB), B.d);
    // The kerb line: A's cut, along A's kerb to the arc, round it, along B's kerb to B's cut.
    std::vector<glm::dvec2> kerb{j + A.d * cutA + nA * hwA, j + A.d * tA + nA * hwA};
    const glm::dvec2 ta = kerb.back() - centre, tb = j + B.d * tB + nB * hwB - centre;
    const double a0 = std::atan2(ta.y, ta.x);
    double sweep = std::atan2(tb.y, tb.x) - a0;
    sweep -= 2.0 * kPi * std::round(sweep / (2.0 * kPi));  // the short way round
    const int segs = c.lod == 0 ? 8 : 3;
    for (int k = 1; k <= segs; ++k) {
        const double a = a0 + sweep * k / segs;
        kerb.push_back(centre + radius * glm::dvec2(std::cos(a), std::sin(a)));
    }
    kerb.push_back(j + B.d * cutB + nB * hwB);

    const double lift = std::min(liftOf(A.road->kind), liftOf(B.road->kind)) - 0.005;
    const auto road = [&](glm::dvec2 p) { return roadHeight(c.island, p) + lift + c.lodLift(); };
    const auto top = [&](glm::dvec2 p) { return roadHeight(c.island, p) + kKerbHeight + c.lodLift(); };
    const auto uv = [&](glm::dvec2 p) { return glm::vec2(p - j); };

    // Sidewalk: a fan from the outer corner over A's cut edge, the kerb line and B's cut edge.
    std::vector<glm::dvec2> rim{j + A.d * cutA + nA * (hwA + swA)};
    rim.insert(rim.end(), kerb.begin(), kerb.end());
    rim.push_back(j + B.d * cutB + nB * (hwB + swB));
    c.m.surface = kWalk;
    for (std::size_t k = 1; k < rim.size(); ++k)
        upTri(c, c.local(outer, top(outer)), c.local(rim[k - 1], top(rim[k - 1])),
              c.local(rim[k], top(rim[k])), uv(outer), uv(rim[k - 1]), uv(rim[k]));
    // Asphalt between the arc and the kerb lines' corner.
    c.m.surface = kAsphalt;
    for (std::size_t k = 2; k + 1 < kerb.size(); ++k)
        upTri(c, c.local(kerbCorner, road(kerbCorner)), c.local(kerb[k - 1], road(kerb[k - 1])),
              c.local(kerb[k], road(kerb[k])), uv(kerbCorner), uv(kerb[k - 1]), uv(kerb[k]));
    // Kerb faces towards the carriageway; skirts on the two outer edges.
    c.m.surface = kKerb;
    for (std::size_t k = 1; k < kerb.size(); ++k) {
        const glm::dvec2 p = kerb[k - 1], q = kerb[k];
        wall(c, p, q, road(p), top(p), road(q), top(q), outer);
    }
    for (const glm::dvec2 end : {rim.front(), rim.back()})
        wall(c, end, outer, top(end) - kSkirtDepth, top(end), top(outer) - kSkirtDepth, top(outer),
             kerbCorner);
}

}  // namespace

void addCorners(Ctx& c, const Near& near) {
    std::map<std::pair<long long, long long>, std::vector<Arm>> junctions;
    for (const town::Road* r : near.roads)
        for (std::size_t i = 0; i < r->pts.size(); ++i) {
            const glm::dvec2 p = r->pts[i];
            if (!c.owns(p)) continue;
            auto& arms = junctions[{std::llround(p.x * 100.0), std::llround(p.y * 100.0)}];
            const auto add = [&](std::size_t seg, bool forward, glm::dvec2 to) {
                const glm::dvec2 d = glm::normalize(to - p);
                arms.push_back({r, seg, forward, d, std::atan2(d.y, d.x)});
            };
            if (i > 0) add(i - 1, false, r->pts[i - 1]);
            if (i + 1 < r->pts.size()) add(i, true, r->pts[i + 1]);
        }
    for (auto& [key, arms] : junctions) {
        if (arms.size() < 3) continue;  // two arms: a bend or a road's own end
        std::sort(arms.begin(), arms.end(), [](const Arm& a, const Arm& b) { return a.angle < b.angle; });
        const glm::dvec2 j = arms[0].forward ? arms[0].road->pts[arms[0].seg]
                                              : arms[0].road->pts[arms[0].seg + 1];
        for (std::size_t i = 0; i < arms.size(); ++i) {
            const Arm& a = arms[i];
            const Arm& b = arms[(i + 1) % arms.size()];
            double turn = b.angle - a.angle;
            if (turn <= 0.0) turn += 2.0 * kPi;
            if (a.road == b.road || turn < 0.35 || turn > 2.8) continue;  // 20°..160°
            if (a.road->sidewalk <= 0.0 || b.road->sidewalk <= 0.0) continue;
            corner(c, near, j, a, b);
        }
    }
}

}  // namespace gen::roadparts
