#include "crowd/sidewalks.hpp"

#include <algorithm>
#include <cmath>

namespace crowd {

namespace {

// Whether segments ab and cd cross (proper intersection).
bool crosses(glm::dvec2 a, glm::dvec2 b, glm::dvec2 c, glm::dvec2 d) {
    const auto side = [](glm::dvec2 p, glm::dvec2 q, glm::dvec2 r) {
        const glm::dvec2 u = q - p, v = r - p;
        return u.x * v.y - u.y * v.x;
    };
    const double d1 = side(a, b, c), d2 = side(a, b, d), d3 = side(c, d, a), d4 = side(c, d, b);
    return ((d1 > 0) != (d2 > 0)) && ((d3 > 0) != (d4 > 0));
}

double distanceToSegment(glm::dvec2 p, glm::dvec2 a, glm::dvec2 b) {
    const glm::dvec2 ab = b - a;
    const double t = glm::dot(ab, ab) > 0.0 ? std::clamp(glm::dot(p - a, ab) / glm::dot(ab, ab), 0.0, 1.0) : 0.0;
    return glm::length(a + ab * t - p);
}

}  // namespace

traffic::Lanes buildSidewalks(const town::Plan& plan) {
    using traffic::Lane;
    const std::vector<town::Road>& roads = plan.roads().roads;
    traffic::Lanes out;
    std::vector<traffic::Stretch> edges;
    traffic::stretches(roads, out.nodes, edges);

    // At a junction a sidewalk stops where the other roads' sidewalks run.
    std::vector<std::vector<std::size_t>> at(out.nodes.size());
    for (std::size_t e = 0; e < edges.size(); ++e)
        for (const int n : {edges[e].n0, edges[e].n1}) at[std::size_t(n)].push_back(e);
    const auto trimAt = [&](int n, std::size_t self) {
        if (out.nodes[std::size_t(n)].degree < 3) return 0.0;
        double t = 0.0;
        for (const std::size_t e : at[std::size_t(n)])
            if (e != self) t = std::max(t, roads[edges[e].road].width * 0.5 + roads[edges[e].road].sidewalk * 0.5);
        return t;
    };
    // First 15 m of each stretch's centre line from node n (to see what a link crosses).
    const auto mouth = [&](std::size_t e, int n, glm::dvec2& a, glm::dvec2& b) {
        const traffic::Stretch& s = edges[e];
        const town::Road& r = roads[s.road];
        const bool fromStart = s.n0 == n;
        a = r.pts[fromStart ? s.i0 : s.i1];
        const glm::dvec2 next = r.pts[fromStart ? s.i0 + 1 : s.i1 - 1];
        b = a + glm::normalize(next - a) * std::min(15.0, glm::length(next - a));
    };

    struct Way {
        std::size_t edge;
        int side, from, to;
    };
    std::vector<Way> ways;
    std::vector<std::vector<int>> arriving(out.nodes.size()), leaving(out.nodes.size());
    for (std::size_t e = 0; e < edges.size(); ++e) {
        const traffic::Stretch& s = edges[e];
        const town::Road& r = roads[s.road];
        if (r.sidewalk <= 0.0) continue;
        const std::vector<glm::dvec2> centre(r.pts.begin() + std::ptrdiff_t(s.i0), r.pts.begin() + std::ptrdiff_t(s.i1) + 1);
        for (const int side : {1, -1}) {
            const std::vector<glm::dvec2> line = traffic::trimLine(
                traffic::offsetLine(centre, side * (r.width * 0.5 + r.sidewalk * 0.5)), trimAt(s.n0, e), trimAt(s.n1, e));
            for (const bool forward : {true, false}) {
                Lane l;
                l.pts = line;
                if (!forward) std::reverse(l.pts.begin(), l.pts.end());
                traffic::measure(l);
                l.speed = kWalkSpeed;
                l.halfWidth = r.sidewalk * 0.5;
                l.roadSide = float(forward ? -side : side);
                const int from = forward ? s.n0 : s.n1, to = forward ? s.n1 : s.n0;
                l.node = to;
                const int id = int(out.lanes.size());
                ways.push_back({e, side, from, to});
                arriving[std::size_t(to)].push_back(id);
                leaving[std::size_t(from)].push_back(id);
                for (const glm::dvec2& q : l.pts) {
                    std::vector<int>& list = out.byCell[traffic::cellKey(grid::cellAt(q.x, q.y))];
                    if (list.empty() || list.back() != id) list.push_back(id);
                }
                out.lanes.push_back(std::move(l));
            }
        }
    }

    for (std::size_t n = 0; n < out.nodes.size(); ++n) {
        const glm::dvec2 centre = out.nodes[n].pos;
        for (const int a : arriving[n])
            for (const int b : leaving[n]) {
                const Way &wa = ways[std::size_t(a)], &wb = ways[std::size_t(b)];
                if (wa.edge == wb.edge && wa.side == wb.side) continue;  // back the same way
                const glm::dvec2 p0 = out.lanes[std::size_t(a)].pts.back(), p1 = out.lanes[std::size_t(b)].pts.front();
                const bool overOwn = wa.edge == wb.edge;  // across this road at its end
                if (!overOwn) {
                    const double narrow = std::min(roads[edges[wa.edge].road].width, roads[edges[wb.edge].road].width) * 0.5;
                    if (distanceToSegment(centre, p0, p1) < 0.9 * narrow) continue;  // through the middle
                    if (glm::length(p1 - p0) > 30.0) continue;
                }
                bool crossing = overOwn;
                for (const std::size_t e : at[n]) {
                    glm::dvec2 m0, m1;
                    mouth(e, int(n), m0, m1);
                    crossing = crossing || crosses(p0, p1, m0 + glm::normalize(m1 - m0) * 0.01, m1);
                }
                Lane link;
                link.link = true;
                link.crossing = crossing;
                link.node = int(n);
                link.pts = {p0, p1};
                if (glm::length(p1 - p0) < 1e-6) link.pts[1] += glm::dvec2(1e-3, 0.0);
                traffic::measure(link);
                link.speed = kWalkSpeed;
                link.halfWidth = 0.6;
                link.next = {b};
                out.lanes[std::size_t(a)].next.push_back(int(out.lanes.size()));
                out.lanes.push_back(std::move(link));
            }
    }
    return out;
}

}  // namespace crowd
