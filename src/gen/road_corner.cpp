                                                                                         
                                                                                               
                                                                                           
                                                                                                
                                                                                              
                                                                                             
                                                                                             
                                                                                              
                                             
#include "gen/road_parts.hpp"

#include <algorithm>
#include <array>
#include <map>
#include <utility>
#include <vector>

namespace gen::roadparts {
namespace {

constexpr double kMaxCut = 25.0;                                                             

                                                                                           
struct KerbUv {
    std::vector<glm::dvec2> line;
    std::vector<double> along{0.0};
    explicit KerbUv(std::vector<glm::dvec2> l) : line(std::move(l)) {
        for (std::size_t k = 1; k < line.size(); ++k) along.push_back(along.back() + glm::length(line[k] - line[k - 1]));
    }
                                                                             
    glm::vec2 operator()(glm::dvec2 p) const {
        double best = 1e18, at = 0.0;
        for (std::size_t k = 1; k < line.size(); ++k) {
            const glm::dvec2 e = line[k] - line[k - 1];
            const double len2 = std::max(glm::dot(e, e), 1e-12);
            const double f = std::clamp(glm::dot(p - line[k - 1], e) / len2, 0.0, 1.0);
            const double d = glm::length(p - (line[k - 1] + e * f));
            if (d < best) best = d, at = along[k - 1] + f * (along[k] - along[k - 1]);
        }
        return {float(best), float(at)};
    }
};

struct Arm {
    const town::Road* road;
    std::size_t seg;                                     
    bool forward;                                             
    glm::dvec2 d;                                    
    double angle;
};

                                                                                               
                                                                                               
                                                                                                 
                                                                                            
                                                                   
struct Cut {
    double at = -1.0, local = 0.0;
    glm::dvec2 base{0.0}, dir{0.0}, kerb{0.0}, outer{0.0};
};
Cut cutOf(const Near& near, const Arm& a, double s) {
    const town::Road& r = *a.road;
    double before = 0.0;
    for (std::size_t seg = a.seg;;) {
        const glm::dvec2 p = r.pts[seg], q = r.pts[seg + 1];
        const double len = glm::length(q - p);
        const glm::dvec2 u = (q - p) / len, n = glm::dvec2(-u.y, u.x) * s;
        if (glm::dot(a.forward ? u : -u, a.d) < std::cos(0.35)) return {};
        const auto runs = sidewalkRuns(near, r, seg, s);
        if (!runs.empty()) {
            const double t = a.forward ? runs.front().first : runs.back().second, local = a.forward ? t : len - t;
                                                                                               
                                                                                          
            if (before > 0.0 && local > 2.0 * (r.width * 0.5 + r.sidewalk) + 1.0) return {};
            const glm::dvec2 c = p + u * t, hw = n * (r.width * 0.5);
            return {before + local, local, a.forward ? p : q, a.forward ? u : -u, c + hw, c + hw + n * r.sidewalk};
        }
        before += len;
        if (before > kMaxCut || (a.forward ? seg + 2 >= r.pts.size() : seg == 0)) return {};
        const glm::dvec2 v = a.forward ? q : p;                                    
        for (const town::Road* o : near.roads)
            if (o != &r && std::any_of(o->pts.begin(), o->pts.end(), [&](glm::dvec2 w) { return glm::length(w - v) < 1e-6; }))
                return {};
        seg = a.forward ? seg + 1 : seg - 1;
    }
}

                                              
glm::dvec2 lineCross(glm::dvec2 p, glm::dvec2 d, glm::dvec2 q, glm::dvec2 e) {
    const glm::dvec2 w = q - p;
    return p + d * ((w.x * e.y - w.y * e.x) / (d.x * e.y - d.y * e.x));
}

                                                     
void upTri(Ctx& c, glm::vec3 a, glm::vec3 b, glm::vec3 d, glm::vec2 ta, glm::vec2 tb, glm::vec2 td) {
    const float y = glm::cross(b - a, d - a).y;
    if (std::abs(y) < 1e-5f) return;
    if (y > 0.0f) c.m.tri(a, b, d, ta, tb, td);
    else c.m.tri(a, d, b, ta, td, tb);
}

                                                                             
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

                                                                                              
void corner(Ctx& c, const Near& near, glm::dvec2 j, const Arm& A, const Arm& B) {
    const double hwA = A.road->width * 0.5, hwB = B.road->width * 0.5;
    const double swA = A.road->sidewalk, swB = B.road->sidewalk;
    const Cut ca = cutOf(near, A, A.forward ? 1.0 : -1.0), cb = cutOf(near, B, B.forward ? -1.0 : 1.0);
    if (ca.at < 0.0 || cb.at < 0.0 || ca.at > kMaxCut || cb.at > kMaxCut) return;
                                                            
    const glm::dvec2 dA = ca.dir, dB = cb.dir, bA = ca.base, bB = cb.base;
    const glm::dvec2 nA(-dA.y, dA.x), nB(dB.y, -dB.x);                       

                                                                                  
    glm::dvec2 centre{0.0};
    double tA = 0.0, tB = 0.0, radius = 0.0;
    for (const double f : {1.0, 0.6, 0.3}) {
        const double r = (std::min(swA, swB) + 0.5) * f;
        const glm::dvec2 ctr = lineCross(bA + nA * (hwA + r), dA, bB + nB * (hwB + r), dB);
        const double a = glm::dot(ctr - bA, dA), b = glm::dot(ctr - bB, dB);
        if (a <= ca.local && b <= cb.local) {
            centre = ctr, tA = a, tB = b, radius = r;
            break;
        }
    }
    if (radius <= 0.0) return;

    const glm::dvec2 kerbCorner = lineCross(bA + nA * hwA, dA, bB + nB * hwB, dB);
    const glm::dvec2 outer = lineCross(bA + nA * (hwA + swA), dA, bB + nB * (hwB + swB), dB);
                                                                                              
    std::vector<glm::dvec2> kerb{ca.kerb, bA + dA * tA + nA * hwA};
    const glm::dvec2 ta = kerb.back() - centre, tb = bB + dB * tB + nB * hwB - centre;
    const double a0 = std::atan2(ta.y, ta.x);
    double sweep = std::atan2(tb.y, tb.x) - a0;
    sweep -= 2.0 * kPi * std::round(sweep / (2.0 * kPi));                        
    const int segs = c.lod == 0 ? 8 : 3;
    for (int k = 1; k <= segs; ++k) {
        const double a = a0 + sweep * k / segs;
        kerb.push_back(centre + radius * glm::dvec2(std::cos(a), std::sin(a)));
    }
    kerb.push_back(cb.kerb);

    const double lift = std::min(liftOf(A.road->kind), liftOf(B.road->kind)) - 0.005;
    const auto road = [&](glm::dvec2 p) { return c.street(p, lift); };
    const auto top = [&](glm::dvec2 p) { return c.street(p) + kKerbHeight; };
    const auto uv = [&](glm::dvec2 p) { return glm::vec2(p - j); };

                                                                                               
    std::vector<glm::dvec2> rim{ca.outer};
    rim.insert(rim.end(), kerb.begin(), kerb.end());
    rim.push_back(cb.outer);
    for (const auto* other : near.roads) {
        if (other == A.road || other == B.road) continue;
        for (std::size_t k = 1; k < other->pts.size(); ++k) {
            const auto a = other->pts[k - 1], b = other->pts[k];
            if (town::segmentDistance(j, a, b) > kMaxCut + other->width) continue;
            const auto blocked = [&](glm::dvec2 p) {
                return town::segmentDistance(p, a, b) < other->width * .5 - .03 && !near.raisedAt(other, p);
            };
            if (blocked(outer) || blocked(kerbCorner) || blocked((outer + ca.outer) * .5) ||
                blocked((outer + cb.outer) * .5)) return;
        }
    }
    // Keep the entire footprint in double precision. Subtracting the rendered
    // fan triangle by triangle left thin slivers with upright walls on each ray.
    for (const auto& cut : {ca,cb}) {
        c.cornerCuts.push_back({kerbCorner,cut.kerb,cut.outer});
        c.cornerCuts.push_back({kerbCorner,cut.outer,outer});
    }
    if (!c.owns(j)) return; // Neighbouring cells also need the cuts for their clipped strips.
    const KerbUv walk(kerb);
    const auto fill = [&](glm::dvec2 p) { return uv(p) + glm::vec2(kJunctionUv, 0.0f); };                   
    const glm::vec2 apex(walk(outer).x, float(walk.along.back() * 0.5));                        
    c.m.surface = kWalk;
    for (std::size_t k = 1; k < rim.size(); ++k)
        upTri(c, c.local(outer, top(outer)), c.local(rim[k - 1], top(rim[k - 1])),
              c.local(rim[k], top(rim[k])), apex, walk(rim[k - 1]), walk(rim[k]));
                                                          
    c.m.surface = kAsphalt;
    for (std::size_t k = 2; k + 1 < kerb.size(); ++k)
        upTri(c, c.local(kerbCorner, road(kerbCorner)), c.local(kerb[k - 1], road(kerb[k - 1])),
              c.local(kerb[k], road(kerb[k])), fill(kerbCorner), fill(kerb[k - 1]), fill(kerb[k]));
                                                                         
    c.m.surface = kKerb;
    for (std::size_t k = 1; k < kerb.size(); ++k) {
        const glm::dvec2 p = kerb[k - 1], q = kerb[k];
        wall(c, p, q, road(p), top(p), road(q), top(q), outer);
    }
    for (const auto end : {ca.outer, cb.outer})
        wall(c, end, outer, top(end) - kSkirtDepth, top(end), top(outer) - kSkirtDepth, top(outer), kerbCorner);
    const auto delta = lineCross(nA * kBank, dA, nB * kBank, dB);

    const auto room = [&](glm::dvec2 end, glm::dvec2 dir) {
        const double advance = glm::dot(delta, dir);
        return advance > 1e-6 ? std::max(0.0, glm::dot(end - outer, dir) - .02) / advance : 1.0;
    };
    const auto toe = outer + delta * std::min({1.0, room(ca.outer, dA), room(cb.outer, dB),
                                              2.5 * kBank / std::max(glm::length(delta), kBank)});
    bank(c, ca.outer, outer, top(ca.outer), top(outer), ca.outer + nA * kBank, toe);
    bank(c, outer, cb.outer, top(outer), top(cb.outer), toe, cb.outer + nB * kBank);
}

                                                                                                
                                                                                             
                                                     
void outside(Ctx& c, const Near& near, glm::dvec2 j, const Arm& A, const Arm& B) {
    // Continue from the actual strip ends. A sharp bend of a single road
    // has already used up a width of mitre on each side of the gap.
    const bool bend = A.road == B.road;
    const auto nA = glm::dvec2(-A.d.y, A.d.x) - (bend ? A.d : glm::dvec2(0));
    const auto nB = glm::dvec2(B.d.y, -B.d.x) - (bend ? B.d : glm::dvec2(0));
    const double a0 = std::atan2(nA.y, nA.x);
    const double sweep = std::atan2(nA.x*nB.y-nA.y*nB.x, glm::dot(nA,nB));
    if (sweep <= 1e-8) return;
    const int segs = std::max(2, int(std::ceil(sweep / (c.lod == 0 ? 0.2 : 0.5))));
    const auto top = [&](glm::dvec2 p) { return c.street(p) + kKerbHeight; };
    const auto road = [&](glm::dvec2 p) { return c.street(p, liftOf(A.road->kind)); };
    std::vector<glm::dvec2> in, out;
    for (int k = 0; k <= segs; ++k) {
        const double f = double(k) / segs, a = a0 + sweep * f;
        const double hw = glm::mix(A.road->width, B.road->width, f) * 0.5, sw = glm::mix(A.road->sidewalk, B.road->sidewalk, f);
        const auto u = glm::length(nA) * glm::dvec2(std::cos(a), std::sin(a));
        in.push_back(j + u * hw);
        out.push_back(j + u * (hw + sw));
    }
    // A shared endpoint can be inside an unrelated through street. The clipped
    // bands already cover the junction in that case, including the outer kerb.
    for (const auto* other : near.roads) {
        if (other == A.road || other == B.road) continue;
        for (std::size_t i=1; i<other->pts.size(); ++i) {
            const auto a=other->pts[i-1], b=other->pts[i];
            const double half=other->width*.5;
            if (town::segmentDistance(j,a,b) > half+glm::length(nA)*std::max(A.road->halfCorridor(), B.road->halfCorridor())+kBank ||
                near.raisedAt(other,j)) continue;
            for (int k=0;k<=segs;++k)
                if (town::segmentDistance(in[k],a,b) < half || town::segmentDistance(out[k],a,b) < half) return;
        }
    }
    c.m.surface = kAsphalt;
    const auto base = [&](glm::dvec2 p) { return c.local(p, road(p) - .005); };
    const auto uv = [&](glm::dvec2 p) { return glm::vec2(p-j) + glm::vec2(kJunctionUv,0); };
    for (int k = 1; k <= segs; ++k)
        upTri(c, base(j), base(in[k-1]), base(in[k]), uv(j), uv(in[k-1]), uv(in[k]));
    c.m.surface = kWalk;
    const KerbUv walk(in);
    for (int k = 1; k <= segs; ++k) {
        const auto uvIn = [&](int i) { return glm::vec2(0.0f, float(walk.along[std::size_t(i)])); };
        const auto uvOut = [&](int i) { return glm::vec2(float(glm::length(out[std::size_t(i)] - in[std::size_t(i)])), uvIn(i).y); };
        upTri(c, c.local(in[k - 1], top(in[k - 1])), c.local(out[k - 1], top(out[k - 1])), c.local(out[k], top(out[k])),
              uvIn(k - 1), uvOut(k - 1), uvOut(k));
        upTri(c, c.local(in[k - 1], top(in[k - 1])), c.local(out[k], top(out[k])), c.local(in[k], top(in[k])),
              uvIn(k - 1), uvOut(k), uvIn(k));
    }
    for (int k = 1; k <= segs; ++k) {
        c.m.surface = kKerb;
        wall(c, in[k - 1], in[k], road(in[k - 1]), top(in[k - 1]), road(in[k]), top(in[k]), out[k]);
        bank(c, out[k - 1], out[k], top(out[k - 1]), top(out[k]),
             out[k - 1] + glm::normalize(out[k - 1] - j) * kBank, out[k] + glm::normalize(out[k] - j) * kBank);
    }
}

                                                                                              
                                                                                
void squareEnd(Ctx& c, const Near& near, glm::dvec2 j, const Arm& X, bool left, double s, const Arm& Y, glm::dvec2 nY) {
    const double hw = X.road->width * 0.5, sw = X.road->sidewalk, hwY = Y.road->width * 0.5;
    const Cut cx = cutOf(near, X, s);
    if (cx.at < 0.0 || cx.at > kMaxCut) return;
    const glm::dvec2 d = cx.dir, b = cx.base, n = left ? glm::dvec2(-d.y, d.x) : glm::dvec2(d.y, -d.x);
    const glm::dvec2 kerbEnd = lineCross(b + n * hw, d, j + nY * hwY, Y.d);
    const glm::dvec2 outerEnd = lineCross(b + n * (hw + sw), d, j + nY * hwY, Y.d);
    const glm::dvec2 kerbCut = cx.kerb, outerCut = cx.outer;
    if (glm::dot(kerbEnd - b, d) > cx.local - 0.05 || glm::dot(outerEnd - b, d) > cx.local - 0.05) return;
    const auto top = [&](glm::dvec2 p) { return c.street(p) + kKerbHeight; };
    const auto road = [&](glm::dvec2 p) { return c.street(p, liftOf(Y.road->kind)); };
    const auto uv = [&](glm::dvec2 p) { return glm::vec2(std::abs(glm::dot(p - kerbCut, n)), glm::dot(p - kerbCut, d)); };
    c.cornerCuts.push_back({kerbCut,outerCut,outerEnd});
    c.cornerCuts.push_back({kerbCut,outerEnd,kerbEnd});
    c.m.surface = kWalk;
    upTri(c, c.local(kerbCut, top(kerbCut)), c.local(outerCut, top(outerCut)), c.local(outerEnd, top(outerEnd)), uv(kerbCut),
          uv(outerCut), uv(outerEnd));
    upTri(c, c.local(kerbCut, top(kerbCut)), c.local(outerEnd, top(outerEnd)), c.local(kerbEnd, top(kerbEnd)), uv(kerbCut),
          uv(outerEnd), uv(kerbEnd));
    c.m.surface = kKerb;
    wall(c, kerbCut, kerbEnd, road(kerbCut), top(kerbCut), road(kerbEnd), top(kerbEnd), outerCut);
    wall(c, kerbEnd, outerEnd, road(kerbEnd), top(kerbEnd), road(outerEnd), top(outerEnd), outerCut);
    const auto delta = lineCross(outerCut + n * kBank, d, outerEnd, Y.d) - outerEnd;
    const double room = std::max(0.0, glm::dot(outerCut - outerEnd, d) - .02);
    const auto toe = outerEnd + delta * std::min(1.0, room / std::max(glm::dot(delta, d), .02));
    bank(c, outerCut, outerEnd, top(outerCut), top(outerEnd), outerCut + n * kBank, toe);
}

bool endsAt(const town::Road& r, glm::dvec2 j) {
    return glm::length(r.pts.front() - j) < 1e-6 || glm::length(r.pts.back() - j) < 1e-6;
}

}              

void addCorners(Ctx& c, const Near& near) {
    std::map<std::pair<long long, long long>, std::vector<Arm>> junctions;
    for (const town::Road* r : near.roads)
        for (std::size_t i = 0; i < r->pts.size(); ++i) {
            const glm::dvec2 p = r->pts[i];
            const auto offset=p-c.origin;
            if (glm::any(glm::lessThan(offset,glm::dvec2(-kMaxCut-12.))) ||
                glm::any(glm::greaterThan(offset,glm::dvec2(grid::kCellSize+kMaxCut+12.)))) continue;
            auto& arms = junctions[{std::llround(p.x * 100.0), std::llround(p.y * 100.0)}];
            const auto add = [&](std::size_t seg, bool forward, glm::dvec2 to) {
                const glm::dvec2 d = glm::normalize(to - p);
                arms.push_back({r, seg, forward, d, std::atan2(d.y, d.x)});
            };
            if (i > 0) add(i - 1, false, r->pts[i - 1]);
            if (i + 1 < r->pts.size()) add(i, true, r->pts[i + 1]);
        }
    for (auto& [key, arms] : junctions) {
        const glm::dvec2 j = arms[0].forward ? arms[0].road->pts[arms[0].seg]
                                              : arms[0].road->pts[arms[0].seg + 1];
        if (std::any_of(arms.begin(), arms.end(), [](const Arm& a) { return a.road->sidewalk > 0.; })) {
            for (const auto* r : near.roads) {
                if (r->sidewalk > 0. || std::any_of(arms.begin(), arms.end(), [r](const Arm& a) { return a.road == r; })) continue;
                for (std::size_t k = 1; k < r->pts.size(); ++k) {
                    const auto a = r->pts[k - 1], b = r->pts[k];
                    if (town::segmentDistance(j, a, b) > .001 || glm::distance(a, b) < .001 || near.raisedAt(r, j)) continue;
                    const auto axis = glm::normalize(b - a);
                    arms.push_back({r, k - 1, true, axis, std::atan2(axis.y, axis.x)});
                    arms.push_back({r, k - 1, false, -axis, std::atan2(-axis.y, -axis.x)});
                    break;
                }
            }
        }
        if (arms.size() < 2) continue;
        std::sort(arms.begin(), arms.end(), [](const Arm& a, const Arm& b) { return a.angle < b.angle; });
        for (std::size_t i = 0; i < arms.size(); ++i) {
            const Arm& a = arms[i];
            const Arm& b = arms[(i + 1) % arms.size()];
            double turn = b.angle - a.angle;
            if (turn <= 0.0) turn += 2.0 * kPi;
            if (a.road->sidewalk <= 0.0 && b.road->sidewalk <= 0.0) continue;
            const bool both = a.road->sidewalk > 0.0 && b.road->sidewalk > 0.0;
            if (!c.owns(j) && (!both || a.road==b.road || turn>=kPi)) continue;
            if (a.road == b.road) {
                if (turn > 1.5*kPi && arms.size() == 2) outside(c, near, j, a, b);
                continue;
            }
            if (both && turn > kPi && endsAt(*a.road, j) && endsAt(*b.road, j)) outside(c, near, j, a, b);
            // Rounding is optional. Clipped sidewalk bands cover every angle.
            if (turn < 0.35 || turn > 2.8) continue;              
            const glm::dvec2 na(-a.d.y, a.d.x), nb(b.d.y, -b.d.x);                       
            if (both) corner(c, near, j, a, b);
            else if (a.road->sidewalk > 0.0) squareEnd(c, near, j, a, true, a.forward ? 1.0 : -1.0, b, nb);
            else squareEnd(c, near, j, b, false, b.forward ? -1.0 : 1.0, a, na);
        }
    }
}

void bulbJoins(Ctx& c, const Near& near, const town::Road& r) {
    const std::size_t i = r.pts.size() - 2;
    const glm::dvec2 p = r.pts[i], q = r.pts[i + 1], e = q;
    const double len = glm::length(q - p), hw = r.width * 0.5;
    const glm::dvec2 u = (q - p) / len;
    const BulbRing ring = bulbRing(r);
    const auto top = [&](glm::dvec2 x) { return c.street(x) + kKerbHeight; };
    const auto road = [&](glm::dvec2 x) { return c.street(x, liftOf(r.kind)); };
    for (const double s : {1.0, -1.0}) {
        const auto runs = sidewalkRuns(near, r, i, s);
        if (runs.empty() || runs.back().second >= len - 1e-6) continue;
        const glm::dvec2 n = glm::dvec2(-u.y, u.x) * s, at = p + u * runs.back().second;
        const glm::dvec2 kerb = at + n * hw, outer = at + n * (hw + r.sidewalk);
        auto [in, out] = ring.edge(r, 0);
        const auto other = ring.edge(r, ring.n);
        if (glm::length(other.second - outer) < glm::length(out - outer)) in = other.first, out = other.second;
        if (glm::length(out - outer) > 4.0) continue;                                           
                                                                                
        const double ri = bulbInscribed(r);
        const glm::dvec2 meet = e - u * std::sqrt(std::max(ri * ri - hw * hw, 0.0)) + n * hw;
        const glm::dvec2 rim[] = {kerb, meet, in, out};
        const KerbUv walk({kerb, meet, in});
        c.m.surface = kWalk;
        for (int k = 1; k < 4; ++k)
            upTri(c, c.local(outer, top(outer)), c.local(rim[k - 1], top(rim[k - 1])), c.local(rim[k], top(rim[k])), walk(outer),
                  walk(rim[k - 1]), walk(rim[k]));
        c.m.surface = kKerb;
        wall(c, kerb, meet, road(kerb), top(kerb), road(meet), top(meet), outer);
        wall(c, meet, in, road(meet), top(meet), road(in), top(in), outer);
        bank(c, outer, out, top(outer), top(out), outer + n * kBank,
             out + glm::normalize(out - e) * (kBank / std::cos(ring.step * .5)));
    }
}

}                             
