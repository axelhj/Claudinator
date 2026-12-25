#include "gen/road_mesh.hpp"

#include "gen/road_parts.hpp"

#include "mesh.hpp"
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
    bool whole = false;                                                                            
                                                                                             
    double kerbAt = 0.0, kerbSign = 1.0;
                                                                                              
                                                                           
    double uvAlong = 0.0, median = 0.0;
    glm::dvec2 b() const { return {-a.y, a.x}; }
    glm::dvec2 at(double t, double s) const {
        if (t <= 1e-9) t += mitre[0] * s;
        else if (t >= len - 1e-9) t += mitre[1] * s;
        return o + a * t + b() * s;
    }
};

struct Line {
    double offset;
    const Surface* surface;
    double dash, period;                          
};

void emitMarkings(Ctx& c, const Strip& s, double t0, double t1, const std::vector<double>& h0,
                  const std::vector<double>& h1, const std::vector<Line>& lines) {
    const std::size_t n = s.offsets.size();
    const glm::vec3 up(0, 1, 0);
    if (!c.markings || lines.empty()) return;
    const auto height = [&](const std::vector<double>& h, double off) {
        std::size_t k = 0;
        while (k + 2 < n && s.offsets[k + 1] < off) ++k;
        const double f = (off - s.offsets[k]) / (s.offsets[k + 1] - s.offsets[k]);
        return glm::mix(h[k], h[k + 1], std::clamp(f, 0.0, 1.0)) + kMarkLift;
    };
    for (const Line& l : lines) {
        c.m.surface = *l.surface;
        const double first = std::floor((s.s + t0) / l.period) * l.period - s.s;
        for (double d = first; d < t1; d += l.period) {
            const double a = std::max(t0, d), e = std::min(t1, d + l.dash);
            if (e <= a) continue;
            const double fa = (a - t0) / (t1 - t0), fe = (e - t0) / (t1 - t0);
            const auto pt = [&](double t, double f, double off) {
                return c.local(s.at(t, off), glm::mix(height(h0, off), height(h1, off), f));
            };
            if (c.hideLine && c.hideLine(s.at((a + e) * 0.5, l.offset))) continue;
            const double l0 = l.offset - kLineWidth * 0.5, l1 = l.offset + kLineWidth * 0.5;
            c.quad(pt(a, fa, l0), pt(a, fa, l1), pt(e, fe, l1), pt(e, fe, l0), {0, 0}, {1, 0},
                   {1, 1}, {0, 1}, up);
        }
    }
}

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
            const Band edge = s.bands[k == 0 ? 0 : n - 2];
            c.m.surface = edge == Band::Walk ? kKerb : kRoadEdge;
                                                                                        
                                                                                                
                                                                                       
            const auto across = [&](double t) { return c.hideLine(s.at(t, s.offsets[k])); };
            const bool mouth = edge == Band::Road && c.hideLine && (across(t0) || across((t0 + t1) * 0.5) || across(t1));
            if (mouth) c.m.surface = kAsphalt;
            const double kerb = s.bands[k == 0 ? 0 : n - 2] == Band::Walk ? kKerbHeight : 0.0;
            wall(h0[k] - kSkirtDepth, h0[k] + kerb, h1[k] - kSkirtDepth, h1[k] + kerb,
                 k == 0 ? -side : side);
            if (s.bank[k == 0 ? 0 : 1] && !mouth) {                                      
                                                                                             
                const auto out = [&](double t, double h) {
                    const double drop = s.graded ? std::max(0.0, h - c.island.ground(s.at(t, s.offsets[k]))) : 0.0;
                    return s.offsets[k] + (k == 0 ? -1.0 : 1.0) * (kBank + 1.6 * drop);
                };
                const double sink = 0.08 + c.lodLift();
                const glm::dvec2 q0 = s.at(t0, out(t0, h0[k])), q1 = s.at(t1, out(t1, h1[k]));
                const auto paved = [&](glm::dvec2 p) { return c.city ? c.city->paved(p) : 0.0f; };
                c.m.surface = kBankSurface;
                c.quad(c.local(p0, h0[k] + kerb), c.local(p1, h1[k] + kerb), c.local(q1, c.island.ground(q1) - sink),
                       c.local(q0, c.island.ground(q0) - sink), {0, paved(p0)}, {0, paved(p1)}, {0, paved(q1)},
                       {0, paved(q0)}, up);
            }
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
                c.quad(c.local(a, ya - kSkirtDepth), c.local(b, yb - kSkirtDepth),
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
        for (std::size_t k = 0; k < h.size(); ++k) {
            const double g = s.graded ? s.graded->gradeAt(s.s + t) : roadHeight(c.island, s.at(t, s.offsets[k]));
            h[k] = (s.deck ? s.deck->top(s.s + t, g) : g) + s.lift + c.lodLift();
        }
        return h;
    };
    int k = 0;
    while (k < pieces) {
        const auto owned = [&](int i) {
            return s.whole || c.owns(s.at(std::min((i + 0.5) * kRoadPiece, s.len), 0.0));
        };
        if (!owned(k)) {
            ++k;
            continue;
        }
        int end = k;
        while (end < pieces && owned(end)) ++end;
        const double runEnd = std::min(end * kRoadPiece, s.len);
        double t0 = k * kRoadPiece;
        std::vector<double> h0 = section(t0);
        while (t0 < runEnd - 1e-6) {
            const double t1 = std::min(t0 + c.step(), runEnd);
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
    const double up = lift + c.lodLift();
    const auto at = [&](int ring, int k) {
        const double a = 2.0 * kPi * k / seg, rr = r * ring / rings;
        const glm::dvec2 q = p + rr * glm::dvec2(std::cos(a), std::sin(a));
        return c.local(q, (std::isnan(level) ? roadHeight(c.island, q) : level) + up);
    };
    const auto uv = [&](int ring, int k) {                                                
        const double a = 2.0 * kPi * k / seg, rr = r * ring / rings;
        return glm::vec2(kJunctionUv + float(rr * std::cos(a)), float(rr * std::sin(a)));
    };
    const glm::vec3 centre = c.local(p, (std::isnan(level) ? roadHeight(c.island, p) : level) + up);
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
    for (const double s : {-1.0, 1.0})
        for (const auto [t0, t1] : sidewalkRuns(near, r, i, s)) {
            const std::vector<double> offs = s < 0 ? std::vector<double>{-hw - sw, -hw}
                                                   : std::vector<double>{hw, hw + sw};
            Strip w{p + a * t0, a, t1 - t0, offs, {Band::Walk}, 0.0, true};
            w.bank[s < 0 ? 0 : 1] = true;                   
            w.kerbAt = s * hw, w.kerbSign = s;
            if (t0 == 0.0 && in0) w.mitre[0] = m0, w.joined[0] = true;
            if (t1 == len && in1) w.mitre[1] = m1, w.joined[1] = true;
            emitStrip(c, w);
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

void addPolyline(Ctx& c, const Near& near, const town::Road& r, const town::Viaduct* deck) {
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
        c.asphalt = {Material::DirtTrack, {1.0f, 0.92f, 0.80f}};
        lines.clear();
    }
    const double shift = double((h >> 32) % 4096);
    double at = 0.0;                         
    for (std::size_t i = 0; i < r.pts.size(); ++i) {
        const glm::dvec2 p = r.pts[i];
                                                                                                
                                                                                            
                                                                                           
        if (c.owns(p) && !(deck && deck->over(at))) {
            const double prev = i > 0 ? glm::length(p - r.pts[i - 1]) : 1e9, next = i + 1 < r.pts.size() ? glm::length(r.pts[i + 1] - p) : 1e9;
                                                                         
            const double here = std::abs(halfTurn(r, i)) * hw;
            const bool tight = (i > 0 && here + std::abs(halfTurn(r, i - 1)) * hw > 0.9 * prev) ||
                               (i + 1 < r.pts.size() && here + std::abs(halfTurn(r, i + 1)) * hw > 0.9 * next);
                                                                                                    
            const bool loose = (i == 0 || (i + 1 == r.pts.size() && !r.deadEnd)) && !near.meets(p, &r);
            const bool pinned = std::any_of(r.profile().pins.begin(), r.profile().pins.end(), [&](glm::dvec2 pin) { return std::abs(pin.x - at) < 1e-6; });
            if (!r.grade || (pinned && std::abs(r.gradeAt(at) - roadHeight(c.island, p)) < 0.05))
                disc(c, p, hw, lift - 0.01, std::numeric_limits<double>::quiet_NaN(), loose);
            else if (tight)                                                       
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
        Strip road{p, (q - p) / len, len, highway ? std::vector<double>{-hw, -1.5, 1.5, hw} : std::vector<double>{-hw, 0.0, hw},
                   highway ? std::vector<Band>{Band::Road, Band::Road, Band::Road} : std::vector<Band>{Band::Road, Band::Road}, lift};
        road.uvAlong = segStart + shift, road.median = highway ? 1.5 : 0.0;
        road.bank = {r.sidewalk <= 0.0, r.sidewalk <= 0.0};                                 
        road.mitre = {halfTurn(r, i), -halfTurn(r, i + 1)};                                       
        road.deck = deck, road.s = segStart;
        if (r.grade) road.graded = &r;
        emitStrip(c, road, lines);
        if (r.sidewalk > 0.0 && c.lod < 2) sidewalks(c, near, r, i);
    }
    if (r.deadEnd && c.owns(r.pts.back())) {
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
    c.city = &city;
    c.markings = markings;
    Near near;
    near.net = &plan.roads();
    const auto roads = plan.roadsNear(cell, 40.0);
    for (const auto& ref : roads.roads) near.roads.push_back(ref.road);
    for (const town::Road* r : near.roads) addPolyline(c, near, *r, near.deckOf(r));
    if (lod < 2) addCorners(c, near);
}

}                  
