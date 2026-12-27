#include "gen/road_mesh.hpp"
#include "gen/road_paint.hpp"
#include "gen/road_junction.hpp"
#include "gen/sidewalk_fill.hpp"
#include "gen/walk_clearance.hpp"
#include "mesh.hpp"
#include "motorway.hpp"
#include "rng.hpp"
#include <algorithm>
#include <array>
#include <functional>
#include <cmath>
#include <limits>
#include <tuple>
namespace gen {
namespace {
using town::RoadKind;
using namespace roadparts;
enum class Band : std::uint8_t { None, Road, Walk };
struct Strip {
    glm::dvec2 o, a;
    double len;
    std::vector<double> offsets;                      
    std::vector<Band> bands;                           
    double lift = 0.0;
    bool caps = false;                                                                      
    std::array<double, 2> mitre{};
    std::array<bool, 2> joined{};                                                          
    std::array<bool, 2> bank{};                                                              
    const town::Viaduct* deck = nullptr;                                                        
    const town::Road* graded = nullptr;                                                
    double s = 0.0;
    const std::vector<JunctionGrade>* joins = nullptr;
    bool whole = false;                                                                            
    double kerbAt = 0.0, kerbSign = 1.0;
    double uvAlong = 0.0, median = 0.0;
    double trimStart = 0.0, trimEnd = 0.0;
    glm::dvec2 side0{}, side1{};
    double straightStart = 0., straightEnd = 0.;
    glm::dvec2 bank0{1e9}, bank1{1e9};
    glm::dvec2 b() const { return {-a.y, a.x}; }
    glm::dvec2 at(double t, double s) const {
        if (median > 0.) {
            const double f = (t - straightStart) / (len - straightStart - straightEnd);
            return o + a * t + glm::mix(side0, side1, std::clamp(f, 0., 1.)) * s;
        }
        if (t <= 1e-9) t += mitre[0] * s;
        else if (t >= len - 1e-9) t += mitre[1] * s;
        return o + a * t + b() * s;
    }
};
void emitSection(Ctx& c, const Strip& s, double t0, double t1, const std::vector<double>& h0,
                 const std::vector<double>& h1, const std::vector<Line>& lines) {
    const std::size_t n = s.offsets.size();
    const glm::vec3 up(0, 1, 0);
    const auto top = [&](std::size_t band, std::size_t k, double t, const std::vector<double>& h) {
        const double kerb = s.bands[band] == Band::Walk ? kKerbHeight : 0.0;
        return c.local(s.at(t, s.offsets[k]), h[k] + kerb);
    };
    for (std::size_t i = 0; i + 1 < n; ++i) {
        if (s.bands[i] == Band::None || (s.bands[i] == Band::Walk && c.lod == 2)) continue;
        const bool walk = s.bands[i] == Band::Walk;
        c.m.surface = walk ? kWalk : c.asphalt;
        const double mid = (s.offsets[i] + s.offsets[i + 1]) * 0.5;
        const auto across = [&](double off) {
            if (walk) return float((off - s.kerbAt) * s.kerbSign);
            if (std::abs(mid) < s.median) return kJunctionUv + float(off);
            return float(off - (mid < 0.0 ? -s.median : s.median));
        };
        const float s0 = across(s.offsets[i]), s1 = across(s.offsets[i + 1]);
        const float u0 = float(t0 + (walk ? 0.0 : s.uvAlong)), u1 = float(t1 + (walk ? 0.0 : s.uvAlong));
        c.quad(top(i, i, t0, h0), top(i, i + 1, t0, h0), top(i, i + 1, t1, h1), top(i, i, t1, h1),
               {s0, u0}, {s1, u0}, {s1, u1}, {s0, u1}, up);
    }
    if(c.clearance && s.bands.front()==Band::Road)
        c.clearance->add(top(0,0,t0,h0),top(0,0,t1,h1),top(n-2,n-1,t1,h1),top(n-2,n-1,t0,h0));
    emitMarkings(c, s, t0, t1, h0, h1, lines);
    if (c.lod == 2) return;
    const bool raised = s.deck && s.deck->over(s.s + (t0 + t1) * 0.5);
    for (std::size_t k = 0; k < n; ++k) {
        const bool walkL = k > 0 && s.bands[k - 1] == Band::Walk;
        const bool walkR = k + 1 < n && s.bands[k] == Band::Walk;
        const glm::dvec2 p0 = s.at(t0, s.offsets[k]), p1 = s.at(t1, s.offsets[k]);
        const glm::vec3 side(float(s.b().x), 0.0f, float(s.b().y));
        const auto wall = [&](double y00, double y01, double y10, double y11, glm::vec3 facing) {
            c.quad(c.local(p0, y00), c.local(p1, y10), c.local(p1, y11), c.local(p0, y01),
                   {float(t0), 0}, {float(t1), 0}, {float(t1), 1}, {float(t0), 1}, facing);
        };
        if (walkL != walkR) {
            c.m.surface = kKerb;
            wall(h0[k], h0[k] + kKerbHeight, h1[k], h1[k] + kKerbHeight, walkL ? side : -side);
        }
        if ((k == 0 || k + 1 == n) && !raised) {
            const bool walk = (k == 0 ? s.bands.front() : s.bands.back()) == Band::Walk;
            const double off = s.offsets[k], kerb = walk ? kKerbHeight : 0.0;
            const double sign = k == 0 ? -1.0 : 1.0;
            const auto across = [&](double t) { return !walk && c.hideLine && c.hideLine(s.at(t, off)); };
            const auto emitEdge = [&](double a, double b, bool mouth) {
                if (mouth && s.graded) return;
                const double ya = glm::mix(h0[k], h1[k], (a - t0) / (t1 - t0));
                const double yb = glm::mix(h0[k], h1[k], (b - t0) / (t1 - t0));
                const auto pa = s.at(a, off), pb = s.at(b, off);
                const int edge = k == 0 ? 0 : 1;
                const auto limit = [&](double t) { return glm::mix(s.bank0[edge], s.bank1[edge], t / s.len); };
                roadEdge(c, pa, pb, ya + kerb, yb + kerb, side * float(sign), s.bank[edge],
                         walk, mouth, s.graded != nullptr, a > t0, b < t1,
                         s.at(a, off + sign) - pa, s.at(b, off + sign) - pb,
                         limit(a), limit(b));
            };
            splitRoadEdge(t0, t1, across, emitEdge);
        }
    }
    if (s.caps)
        for (const auto& [t, h, facing] : {std::tuple{t0, &h0, -s.a}, std::tuple{t1, &h1, s.a}}) {
            if ((t > 1e-6 && t < s.len - 1e-6) || s.joined[t > 1e-6]) continue;
            c.m.surface = kKerb;
            const glm::vec3 f(float(facing.x), 0.0f, float(facing.y));
            for (std::size_t i = 0; i + 1 < n; ++i) {
                const double kerb = s.bands[i] == Band::Walk ? kKerbHeight : 0.0;
                const glm::dvec2 a = s.at(t, s.offsets[i]), b = s.at(t, s.offsets[i + 1]);
                const double ya = (*h)[i], yb = (*h)[i + 1];
                const double lowA = std::min(ya - kSkirtDepth, c.island.ground(a) - .22);
                const double lowB = std::min(yb - kSkirtDepth, c.island.ground(b) - .22);
                c.quad(c.local(a, lowA), c.local(b, lowB),
                       c.local(b, yb + kerb), c.local(a, ya + kerb), {0, 0}, {1, 0}, {1, 1},
                       {0, 1}, f);
            }
        }
}
void emitStrip(Ctx& c, const Strip& s, const std::vector<Line>& lines = {}) {
    if (s.len <= 0.0) return;
    const int pieces = int(std::ceil(s.len / kRoadPiece - 1e-9));
    const auto section = [&](double t) {
        std::vector<double> h(s.offsets.size());
        for (std::size_t k = 0; k < h.size(); ++k)
            h[k] = stripHeight(c, s.graded, s.deck, s.joins, s.s + t, s.at(t, s.offsets[k]), s.lift);
        return h;
    };
    int k = 0;
    while (k < pieces) {
        const auto owned = [&](int i) {
            return s.whole || c.owns(s.at(std::min((i + 0.5) * kRoadPiece, s.len), 0.0));
        };
        if (!owned(k)) {
            if(c.clearance && s.bands.front()==Band::Road) {
                const double a=std::max(k*kRoadPiece,s.trimStart),b=std::min((k+1)*kRoadPiece,s.len-s.trimEnd);
                const auto d=glm::abs(s.at((a+b)*.5,0.)-c.origin-grid::kCellSize*.5);
                if(b>a && std::max(d.x,d.y)<grid::kCellSize*.5+22.) {
                    const auto h=section(a),j=section(b);
                    const double l=s.offsets.front(),r=s.offsets.back();
                    c.clearance->add(c.local(s.at(a,l),h.front()),c.local(s.at(b,l),j.front()),
                                     c.local(s.at(b,r),j.back()),c.local(s.at(a,r),h.back()));
                }
            }
            ++k;
            continue;
        }
        int end = k;
        while (end < pieces && owned(end)) ++end;
        const double runEnd = std::min(end * kRoadPiece, s.len - s.trimEnd);
        const double runStart = k * kRoadPiece;
        double t0 = std::max(runStart, s.trimStart);
        std::vector<double> h0 = section(t0);
        while (t0 < runEnd - 1e-6) {
            double t1 = std::min(runStart + (std::floor((t0 - runStart) / c.step()) + 1.0) * c.step(), runEnd);
            if (c.lod > 0) {
                const auto edgeAt = [&](double t) {
                    const auto p = s.at(t, 0.0) - c.origin;
                    const auto d = glm::min(p, grid::kCellSize - p);
                    return std::min(d.x, d.y);
                };
                if (std::min(edgeAt(t0), edgeAt(t1)) < 3.0 * kRoadPiece) t1 = std::min(t1, t0 + kRoadPiece);
            }
            if (s.joins && std::any_of(s.joins->begin(), s.joins->end(), [&](const JunctionGrade& join) {
                const double nearest = std::clamp(join.arc, s.s + t0, s.s + t1);
                return join.weight(nearest) > 0.0;
            })) t1 = std::min(t0 + 2.0, t1);
            if (c.surface && c.surface->nearby(s.at((t0 + t1) * .5, 0.), 26. + (t1 - t0) * .5))
                t1 = std::min(t1, t0 + (s.graded ? kRoadPiece : 2.));
            std::vector<double> h1 = section(t1);
            emitSection(c, s, t0, t1, h0, h1, lines);
            t0 = t1, h0 = std::move(h1);
        }
        k = end;
    }
}
void disc(Ctx& c, glm::dvec2 p, double r, double lift, double level = std::numeric_limits<double>::quiet_NaN(),
          bool bank = false) {
    c.m.surface = c.asphalt;
    const int seg = r > 4.0 ? 16 : 12;                                                      
    const int rings = std::max(1, int(std::ceil(r / 3.0)));
    const auto height = [&](glm::dvec2 at) { return std::isnan(level) ? c.street(at, lift) : level + lift + c.lodLift(); };
    const auto at = [&](int ring, int k) {
        const double a = 2.0 * kPi * k / seg, rr = r * ring / rings;
        const glm::dvec2 q = p + rr * glm::dvec2(std::cos(a), std::sin(a));
        return c.local(q, height(q));
    };
    const auto uv = [&](int ring, int k) {                                                
        const double a = 2.0 * kPi * k / seg, rr = r * ring / rings;
        return glm::vec2(kJunctionUv + float(rr * std::cos(a)), float(rr * std::sin(a)));
    };
    const glm::vec3 centre = c.local(p, height(p));
    if(c.clearance && !bank && std::isnan(level)) for(int k=0;k<seg;k+=2)
        c.clearance->add(centre,at(rings,k),at(rings,k+1),at(rings,k+2));
    for (int k = 0; k < seg; ++k) {
        c.m.tri(centre, at(1, k + 1), at(1, k), uv(0, 0), uv(1, k + 1), uv(1, k));
        for (int ring = 1; ring < rings; ++ring) {
            const glm::vec3 a = at(ring, k), b = at(ring, k + 1), d = at(ring + 1, k), e = at(ring + 1, k + 1);
            c.m.tri(a, b, e, uv(ring, k), uv(ring, k + 1), uv(ring + 1, k + 1));
            c.m.tri(a, e, d, uv(ring, k), uv(ring + 1, k + 1), uv(ring + 1, k));
        }
    }
    if (!bank) return;
    c.m.surface = kBankSurface;
    const double sink = 0.08 + c.lodLift();
    const auto foot = [&](int k) {
        const double a = 2.0 * kPi * k / seg;
        const glm::dvec2 q = p + (r + kBank) * glm::dvec2(std::cos(a), std::sin(a));
        return std::pair{c.local(q, c.island.ground(q) - sink), glm::vec2(0.0f, c.city ? c.city->paved(q) : 0.0f)};
    };
    for (int k = 0; k < seg; ++k) {
        const auto [qa, ta] = foot(k);
        const auto [qb, tb] = foot(k + 1);
        const glm::dvec2 rim = p + r * glm::dvec2(std::cos(2.0 * kPi * k / seg), std::sin(2.0 * kPi * k / seg));
        const glm::vec2 t(0.0f, c.city ? c.city->paved(rim) : 0.0f);
        c.quad(at(rings, k), at(rings, k + 1), qb, qa, t, t, tb, ta, glm::vec3(0.0f, 1.0f, 0.0f));
    }
}
void sidewalks(Ctx& c, const Near& near, const town::Road& r, std::size_t i) {
    const glm::dvec2 p = r.pts[i], q = r.pts[i + 1];
    const double hw = r.width * 0.5, sw = r.sidewalk, len = glm::length(q - p);
    const double m0 = halfTurn(r, i), m1 = -halfTurn(r, i + 1);
    const bool in0 = i > 0, in1 = i + 2 < r.pts.size();                                     
    const glm::dvec2 a = (q - p) / len;
    for (const double s : {-1.0, 1.0}) {
        double last = 0.;
        const auto fill = [&](double stop) {
            for (double t=last; t<stop-1e-5; t+=kRoadPiece)
                fillWalk(c,near,r,p+a*t,a,s,std::min(stop-t,kRoadPiece));
        };
        for (const auto [t0, t1] : sidewalkRuns(near, r, i, s)) {
            fill(t0);
            last = t1;
            const std::vector<double> offs = s < 0 ? std::vector<double>{-hw - sw, -hw}
                                                   : std::vector<double>{hw, hw + sw};
            Strip w{p + a * t0, a, t1 - t0, offs, {Band::Walk}, 0.0, true};
            w.bank[s < 0 ? 0 : 1] = true;                   
            w.kerbAt = s * hw, w.kerbSign = s;
            if (t0 == 0.0 && in0) w.mitre[0] = m0, w.joined[0] = true;
            if (t1 == len && in1) w.mitre[1] = m1, w.joined[1] = true;
            emitStrip(c, w);
        }
        fill(len);
    }
}
void bulbWalk(Ctx& c, const town::Road& r) {
    const glm::dvec2 e = r.pts.back();
    const double r0 = bulbRadius(r), sw = r.sidewalk;
    const BulbRing ring = bulbRing(r);
    for (int k = 0; k < ring.n; ++k) {
        const double a0 = ring.a0 + ring.step * k, a1 = a0 + ring.step;
        const glm::dvec2 d0(std::cos(a0), std::sin(a0)), d1(std::cos(a1), std::sin(a1));
        const glm::dvec2 m0 = e + d0 * (r0 + sw * 0.5), m1 = e + d1 * (r0 + sw * 0.5);
        const double len = glm::length(m1 - m0), mitre = std::tan(ring.step * 0.5);
        Strip w{m0, (m1 - m0) / len, len, {-sw * 0.5, sw * 0.5 + ring.grow}, {Band::Walk}, 0.0, false};
        w.mitre = {mitre, -mitre};
        w.bank[0] = true;
        w.whole = true;                                       
        w.kerbAt = sw * 0.5 + ring.grow, w.kerbSign = -1.0;
        emitStrip(c, w);
    }
}
void addPolyline(Ctx& c, const Near& near, const town::Road& r, glm::dvec2 trim) {
    const double hw = r.width * 0.5;
    const double lift = liftOf(r.kind) + town::kLayerLift * r.layer;
    const double reach = r.halfCorridor() + 12.0;
    const glm::dvec2 mn = c.origin - reach, mx = c.origin + grid::kCellSize + reach;
    std::vector<Line> lines;
    if (r.kind == RoadKind::Highway) {                                                      
        for (const double s : {-1.0, 1.0})
            for (const Line& l : {Line{1.5, &kYellow, 1.0, 1.0}, Line{5.0, &kWhite, 3.0, 12.0}, Line{8.5, &kWhite, 1.0, 1.0}})
                lines.push_back({s * l.offset, l.surface, l.dash, l.period});
    } else if (r.kind == RoadKind::Ring) lines = {{-0.2, &kYellow, 1.0, 1.0}, {0.2, &kYellow, 1.0, 1.0}};
    else if (r.width >= 11.0) lines = {{0.0, &kYellow, 3.0, 9.0}};
    if (r.hood < 0 && r.kind != RoadKind::Highway) {
        lines.push_back({-hw + 0.4, &kWhite, 1.0, 1.0});
        lines.push_back({hw - 0.4, &kWhite, 1.0, 1.0});
    }
    c.hideLine = [&](glm::dvec2 p) { return near.blocked(p, &r, 0.0); };
    const std::uint64_t h = rng::hash(c.island.seed(), 0x41535048, std::llround(r.pts.front().x), std::llround(r.pts.front().y),
                                      std::llround(r.pts.back().x), std::llround(r.pts.back().y));
    const float age = float(h & 0xffff) / 65535.0f, warm = float((h >> 16) & 0xffff) / 65535.0f;
    c.asphalt = {Material::Asphalt, glm::vec3(0.88f + 0.26f * age) * glm::vec3(1.0f, 1.0f - 0.03f * warm, 1.0f - 0.07f * warm)};
    if (r.dirt) {
        const glm::vec3 soils[] = {{1.0f,.92f,.8f},{1.35f,1.47f,1.65f},{.62f,.55f,.52f},{1.24f,.89f,.7f}};
        c.asphalt = {Material::DirtTrack, soils[(h>>24)%4]};
        lines.clear();
    }
    const auto joins = junctionGrades(c, near, r);
    const double shift = double((h >> 32) % 4096);
    double at = 0.0;                         
    for (std::size_t i = 0; i < r.pts.size(); ++i) {
        const glm::dvec2 p = r.pts[i];
        const bool trimmed = (i == 0 && trim.x > 0.0) || (i + 1 == r.pts.size() && trim.y > 0.0);
        if (!trimmed && c.owns(p) && !near.deckOf(&r, at, at) &&
            (r.kind != RoadKind::Highway || i == 0 || i + 1 == r.pts.size())) {
            const double prev = i > 0 ? glm::length(p - r.pts[i - 1]) : 1e9, next = i + 1 < r.pts.size() ? glm::length(r.pts[i + 1] - p) : 1e9;
            const double here = std::abs(halfTurn(r, i)) * hw;
            const bool tight = (i > 0 && here + std::abs(halfTurn(r, i - 1)) * hw > 0.9 * prev) ||
                               (i + 1 < r.pts.size() && here + std::abs(halfTurn(r, i + 1)) * hw > 0.9 * next);
            const bool loose = (i == 0 || (i + 1 == r.pts.size() && !r.deadEnd)) && !near.meets(p, &r);
            const bool pinned = std::any_of(r.profile().pins.begin(), r.profile().pins.end(), [&](glm::dvec2 pin) { return std::abs(pin.x - at) < 1e-6; });
            if (!r.grade || (loose && pinned && std::abs(r.gradeAt(at) - roadHeight(c.island, p)) < 0.05))
                disc(c, p, hw, lift - 0.01, std::numeric_limits<double>::quiet_NaN(), loose);
            else if (tight && r.kind != RoadKind::Highway)
                disc(c, p, hw * std::sqrt(1.0 + here * here / (hw * hw)) / std::cos(kPi / 16.0), lift - 0.01, r.gradeAt(at));
        }
        if (i + 1 == r.pts.size()) continue;
        const glm::dvec2 q = r.pts[i + 1];
        const double segStart = at;
        at += glm::length(q - p);
        if (std::max(p.x, q.x) < mn.x || std::min(p.x, q.x) > mx.x || std::max(p.y, q.y) < mn.y ||
            std::min(p.y, q.y) > mx.y)
            continue;
        const double len = glm::length(q - p);
        if (len <= 1e-9) continue;
        const bool highway = r.kind == RoadKind::Highway;                                
        Strip road{p, (q - p) / len, len, pavementOffsets(r),
                   highway ? std::vector<Band>{Band::Road, Band::Road, Band::Road} : std::vector<Band>{Band::Road, Band::Road}, lift};
        if (!highway && !r.grade && c.surface && c.surface->nearby(town::closestOnSegment(c.origin + grid::kCellSize * .5, p, q), len + 24.)) {
            const int bands = int(std::ceil(hw / 2.));
            road.offsets.clear();
            for (int j = -bands; j <= bands; ++j) road.offsets.push_back(hw * j / bands);
            road.bands.assign(2 * bands, Band::Road);
        }
        road.uvAlong = segStart + shift, road.median = highway ? 1.5 : 0.0;
        road.bank = {r.sidewalk <= 0.0, r.sidewalk <= 0.0};                                 
        if (highway) {
            // Only the owning cell sees a terminal cut. Keep the possible mouth
            // perpendicular in every cell, so sections also match at cell seams.
            const double mouth = std::min(kMaxTerminalTrim, .5 * len);
            if (r.pts.size() > 2 && len > kRoadPiece) {
                if (i == 0) road.straightStart = mouth;
                if (i + 2 == r.pts.size()) road.straightEnd = mouth;
            }
            road.side0 = town::motorwayBanks(r, i, road.bank0);
            road.side1 = town::motorwayBanks(r, i + 1, road.bank1);
        } else road.mitre = {halfTurn(r, i), -halfTurn(r, i + 1)};
        road.deck = near.deckOf(&r, segStart + 1e-6, at - 1e-6), road.s = segStart;
        if (i == 0) road.trimStart = trim.x;
        if (i + 2 == r.pts.size()) road.trimEnd = trim.y;
        if (r.grade) road.graded = &r;
        if (!joins.empty()) road.joins = &joins;
        emitStrip(c, road, lines);
        if (r.sidewalk > 0.0 && c.lod < 2) sidewalks(c, near, r, i);
    }
    if (near.hasBulb(&r) && c.owns(r.pts.back())) {
        const bool walk = r.sidewalk > 0.0 && c.lod < 2;
        disc(c, r.pts.back(), bulbRadius(r), lift - 0.005, std::numeric_limits<double>::quiet_NaN(), !walk);
        if (walk) bulbWalk(c, r), bulbJoins(c, near, r);
    }
    c.asphalt = kAsphalt;
}
}              
double roadHeight(const terrain::Island& island, glm::dvec2 p) { return town::roadHeight(island, p); }
double deckHeight(const terrain::Island& island, const town::Viaduct& v, double s, glm::dvec2 p) {
    return v.top(s, roadHeight(island, p)) + liftOf(RoadKind::Highway);
}
void addRoads(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod, bool markings) {
    Ctx c{plan.island(), cell, grid::cellOrigin(cell), lod, MeshBuilder(out)};
    const CityGround city(plan, cell);
    const auto first=out.size();
    WalkClearance clearance;
    c.rail=&plan.railway();
    c.city = &city;
    c.markings = markings;
    Near near;
    near.net = &plan.roads();
    const auto& roads = city.roads();
    for (const auto& ref : roads.roads) near.roads.push_back(ref.road);
    StreetSurface surface(plan.roads(), c.origin);
    if (std::any_of(near.roads.begin(), near.roads.end(), [](const auto* road) { return road->sidewalk > 0.; })) {
        for (const auto* road : near.roads) surface.add(*road);
        c.surface = &surface;
        if(lod<2) c.clearance=&clearance;
    }
    near.collectBulbs();
    if (lod < 2) addCorners(c, near);
    const auto terminals = terminalJunctions(c, near);
    for (const town::Road* r : near.roads) {
        c.lod = r->highwayRoute() ? 0 : lod;
        addPolyline(c, near, *r, terminalTrim(terminals, r));
    }
    c.lod = lod;
    for (const auto& junction : terminals) addTerminalPavement(c, near, junction);
    if(c.clearance) clearance.apply(out,first);
}
}                  
