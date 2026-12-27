                                                                                              
                                                                                       
#pragma once

#include "gen/city_ground.hpp"
#include "gen/road_mesh.hpp"
#include "mesh.hpp"

#include <cmath>
#include <functional>
#include <utility>
#include <vector>

namespace gen::roadparts {

using town::RoadKind;

constexpr double kPi = 3.14159265358979323846;
constexpr float kSkirtDepth = 1.2f;
constexpr double kLineWidth = 0.14, kMarkLift = 0.03;

                                                                                             
                                                                                               
               
const Surface kAsphalt{Material::Asphalt};
constexpr float kJunctionUv = 1000.0f;
const Surface kWalk{Material::Paving};                                                         
const Surface kKerb{Material::Kerb};
const Surface kRoadEdge{Material::Concrete, {0.86f, 0.84f, 0.8f}};                              
const Surface kYellow{Material::TrimPaint, {0.8f, 0.55f, 0.08f}};
const Surface kWhite{Material::TrimPaint, {0.85f, 0.85f, 0.85f}};
                                                                                          
                                                                                        
                                                                                        
const Surface kBankSurface{Material::Ground};
constexpr double kBank = 1.6;

inline double roadLodLift(int lod) { return lod == 0 ? 0.0 : lod == 1 ? 0.25 : 0.9; }

inline double liftOf(RoadKind k) {
    switch (k) {
        case RoadKind::Highway: return 0.075;
        case RoadKind::Ring: return 0.06;
        case RoadKind::Arterial: return 0.045;
        case RoadKind::Collector: return 0.03;
        default: return 0.015;
    }
}

class StreetSurface {
    struct Segment {
        const town::Road* road;
        glm::dvec2 a, axis;
        double length, arc;
    };
    const town::RoadNet& net;
    std::vector<Segment> segments;

public:
    StreetSurface(const town::RoadNet& roads, glm::dvec2 origin) : net(roads), lo(origin - 58.), hi(origin + grid::kCellSize + 58.) {}
    const glm::dvec2 lo, hi;

    void add(const town::Road& road) {
        if (!road.grade || road.sidewalk > 0.) return;
        double arc = 0.;
        for (std::size_t k = 1; k < road.pts.size(); ++k) {
            const auto a = road.pts[k - 1], b = road.pts[k];
            const double length = glm::distance(a, b);
            if (length > .001 && glm::all(glm::greaterThanEqual(glm::max(a, b), lo)) &&
                glm::all(glm::lessThanEqual(glm::min(a, b), hi)))
                segments.push_back({&road, a, (b - a) / length, length, arc});
            arc += length;
        }
    }

    bool nearby(glm::dvec2 p, double room) const {
        for (const auto& seg : segments) {
            const auto d = p - seg.a;
            const double t = std::clamp(glm::dot(d, seg.axis), 0., seg.length);
            if (glm::length(d - t * seg.axis) < room + seg.road->width * .5) return true;
        }
        return false;
    }

    double height(glm::dvec2 p, double base, double lift, double lodLift) const {
        const Segment* best = nullptr;
        double edge = 18., along = 0.;
        for (const auto& seg : segments) {
            const auto d = p - seg.a;
            const double t = std::clamp(glm::dot(d, seg.axis), 0., seg.length);
            const double gap = glm::length(d - t * seg.axis) - seg.road->width * .5;
            if (gap >= edge) continue;
            bool raised = false;
            for (const auto& deck : net.viaducts)
                if (&net.roads[deck.road] == seg.road && deck.over(seg.arc + t)) { raised = true; break; }
            if (!raised) best = &seg, edge = gap, along = t;
        }
        if (!best) return base + lift + lodLift;
        const auto& road = *best->road;
        const double a = std::floor(along / kRoadPiece) * kRoadPiece, b = std::min(a + kRoadPiece, best->length);
        const double y = glm::mix(road.gradeAt(best->arc + a), road.gradeAt(best->arc + b),
                                  b > a ? (along - a) / (b - a) : 0.);
        const double through = y + liftOf(road.kind) + town::kLayerLift * road.layer +
                               (road.highwayRoute() ? 0. : lodLift);
        return glm::mix(through - .012, base + lift + lodLift, glm::smoothstep(2., 18., edge));
    }
};

struct WalkClearance;
struct Ctx {
    const terrain::Island& island;
    grid::CellCoord cell;
    glm::dvec2 origin;                          
    int lod;
    MeshBuilder m;
    std::function<bool(glm::dvec2)> hideLine = nullptr;                                         
    const CityGround* city = nullptr;                                   
    bool markings = true;
    std::vector<std::array<glm::dvec2,3>> cornerCuts{};
    Surface asphalt = kAsphalt;                                                           

    glm::vec3 local(glm::dvec2 p, double y) const {
        return {float(p.x - origin.x), float(y), float(p.y - origin.y)};
    }
    bool owns(glm::dvec2 p) const { return grid::cellAt(p.x, p.y) == cell; }
                                                                                        
    double lodLift() const { return roadLodLift(lod); }
    const StreetSurface* surface = nullptr;
    WalkClearance* clearance=nullptr;
    const town::Railway* rail=nullptr;
    double street(glm::dvec2 p, double lift = 0.) const {
        const double base = roadHeight(island, p);
        return surface ? surface->height(p, base, lift, lodLift()) : base + lift + lodLift();
    }
    double step() const { return kRoadPiece * double(1 << lod); }

                                                            
    void quad(glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec2 ta, glm::vec2 tb,
              glm::vec2 tc, glm::vec2 td, glm::vec3 facing) {
        if (glm::dot(glm::cross(b - a, c - a), facing) >= 0.0f) m.quad(a, b, c, d, ta, tb, tc, td);
        else m.quad(a, d, c, b, ta, td, tc, tb);
    }
};

inline void bank(Ctx& c, glm::dvec2 a, glm::dvec2 b, double ya, double yb, glm::dvec2 qa, glm::dvec2 qb,
                 bool graded = false) {
    const auto uv = [&](glm::dvec2 p) { return glm::vec2(0, c.city ? c.city->paved(p) : 0.0f); };
    const double sink = 0.08 + c.lodLift();
    c.m.surface = kBankSurface;
    const auto va = c.local(a, ya), vb = c.local(b, yb);
    const auto footA = c.local(qa, c.island.ground(qa) - sink), footB = c.local(qb, c.island.ground(qb) - sink);
    const glm::vec3 up(0, 1, 0);

    const auto start = c.m.size();
    const double first = glm::cross(vb - va, footB - va).y, second = glm::cross(footB - va, footA - va).y;
    if (first * second < 0.0)
        c.quad(vb, footB, footA, va, uv(b), uv(qb), uv(qa), uv(a), up);
    else
        c.quad(va, vb, footB, footA, uv(a), uv(b), uv(qb), uv(qa), up);
    if (!graded) return;
    // A curved bank narrows towards the inside foot. Its skinny triangles
    // can individually trigger the rock material. Shade by the cross-slope
    // shared by adjoining sections, preserving the actual collision faces.
    const auto normal = [&](glm::vec3 top, glm::vec3 foot) {
        const auto d = foot - top;
        const float run2 = d.x * d.x + d.z * d.z;
        return run2 < 1e-8f ? up : glm::normalize(glm::vec3(-d.x * d.y, run2, -d.z * d.y));
    };
    const auto na = normal(va, footA), nb = normal(vb, footB);
    for (auto k = start; k < c.m.size(); ++k) {
        auto& vertex = c.m.vertices()[k];
        vertex.normal = vertex.pos == va || vertex.pos == footA ? na : nb;
    }
}

inline double bulbRadius(const town::Road& r) { return r.width * 0.5 + 3.5; }

                                                                 
inline double bulbInscribed(const town::Road& r) { return bulbRadius(r) * std::cos(kPi / 16.0); }

                                                                                                
                                                                                              
                                                                                             
                                                                
struct BulbRing {
    double a0, step, grow;
    int n;
                                                                                
    std::pair<glm::dvec2, glm::dvec2> edge(const town::Road& r, int k) const {
        const double a = a0 + step * k, mid = bulbRadius(r) + r.sidewalk * 0.5, c = std::cos(step * 0.5);
        const glm::dvec2 u(std::cos(a), std::sin(a)), e = r.pts.back();
        return {e + u * (mid - (r.sidewalk * 0.5 + grow) / c), e + u * (mid + r.sidewalk * 0.5 / c)};
    }
};
inline BulbRing bulbRing(const town::Road& r) {
    const glm::dvec2 in = glm::normalize(r.pts[r.pts.size() - 2] - r.pts.back());
    const double phi = std::asin(std::min((r.width * 0.5 + r.sidewalk * 0.5) / (bulbRadius(r) + r.sidewalk * 0.5), 1.0));
    const double sweep = 2.0 * kPi - 2.0 * phi;
    const int n = std::max(2, int(std::ceil(sweep / (2.0 * kPi / 16.0))));
    const double step = sweep / n, c = std::cos(step * 0.5), mid = bulbRadius(r) + r.sidewalk * 0.5;
    const double grow = std::max(0.0, (mid - r.sidewalk * 0.5 / c - bulbInscribed(r)) * c) + 0.02;
    return {std::atan2(in.y, in.x) + phi, step, grow, n};
}

                                                                                 
struct Near {
    std::vector<const town::Road*> roads;
    const town::RoadNet* net = nullptr;
    std::vector<const town::Road*> bulbs;

    bool hasBulb(const town::Road* r) const { return std::find(bulbs.begin(), bulbs.end(), r) != bulbs.end(); }

    void collectBulbs() {
        bulbs.clear();
        for (const town::Road* r : roads) {
            if (!r->deadEnd || r->pts.size() < 2) continue;
            const auto tip = r->pts.back();
            const auto ring = bulbRing(*r);
            const double radius = bulbRadius(*r) + r->sidewalk * (.5 + .5 / std::cos(ring.step * .5));
            const bool clear = std::none_of(roads.begin(), roads.end(), [&](const town::Road* other) {
                if (other == r) return false;
                for (std::size_t k = 1; k < other->pts.size(); ++k) {
                    const auto a = other->pts[k - 1], ray = other->pts[k] - a;
                    const double len2 = glm::dot(ray, ray);
                    if (len2 <= 1e-12) continue;
                    const auto p = a + ray * std::clamp(glm::dot(tip - a, ray) / len2, 0.0, 1.0);
                    if (glm::length(p - tip) < radius + other->width * .5 && !raisedAt(other, p))
                        return true;
                }
                return false;
            });
            if (clear) bulbs.push_back(r);
        }
    }

    const town::Viaduct* deckOf(const town::Road* r, double from, double to) const {
        for (const town::Viaduct& v : net->viaducts)
            if (&net->roads[v.road] == r && v.s0 < to && v.s1 > from) return &v;
        return nullptr;
    }
                                                        
    bool meets(glm::dvec2 p, const town::Road* self) const {
        for (const town::Road* o : roads)
            for (std::size_t k = 1; o != self && k < o->pts.size(); ++k)
                if (town::segmentDistance(p, o->pts[k - 1], o->pts[k]) < 0.01) return true;
        return false;
    }
                                           
    bool raisedAt(const town::Road* r, glm::dvec2 p) const {
        const double arc = town::arcLength(*r, p);
        return deckOf(r, arc, arc) != nullptr;
    }
                                                                                               
                                                                                         
                                                                                             
                                                                                              
                                                                                              
                                    
    bool blocked(glm::dvec2 p, const town::Road* self, double margin, double bulbMargin = -1.0,
                 bool flat = false) const {
        if (bulbMargin < 0.0) bulbMargin = margin;
        if (self && raisedAt(self, p)) return false;
        for (const town::Road* r : bulbs)
            if (glm::length(p - r->pts.back()) < bulbRadius(*r) + bulbMargin) return true;
        for (const town::Road* r : roads) {
            if (r == self) continue;
            const std::size_t n = r->pts.size();
            for (std::size_t k = 1; k < n; ++k) {
                if (town::segmentDistance(p, r->pts[k - 1], r->pts[k]) >= r->width * 0.5 + margin) continue;
                                                                                              
                const bool front = k == 1 || glm::length(r->pts[k - 1] - r->pts[0]) < 4.0;
                const bool back = k + 1 == n || glm::length(r->pts[k] - r->pts[n - 1]) < 4.0;
                if (flat && self && ((front && apart(p, *self, *r, true)) || (back && apart(p, *self, *r, false))))
                    continue;
                if (raisedAt(r, p)) break;
                return true;
            }
        }
        return false;
    }
                                                                                               
                                                                                            
    static bool apart(glm::dvec2 p, const town::Road& self, const town::Road& o, bool front) {
        const std::size_t m = o.pts.size();
        const glm::dvec2 e = front ? o.pts[0] : o.pts[m - 1];
        glm::dvec2 in = front ? o.pts[1] : o.pts[m - 2];
        for (std::size_t k = 1; k < m && glm::length(in - e) < 4.0; ++k) in = front ? o.pts[k] : o.pts[m - 1 - k];
        const std::size_t n = self.pts.size();
        for (std::size_t j = 0; j < n; ++j) {
            if (glm::length(self.pts[j] - e) >= 1e-6) continue;
            if (glm::dot(p - e, in - e) < 0.0) return true;
            const glm::dvec2 d = self.pts[std::min(j + 1, n - 1)] - self.pts[j > 0 ? j - 1 : 0];
            const auto side = [&](glm::dvec2 q) { return d.x * (q.y - e.y) - d.y * (q.x - e.x); };
            return side(p) * side(in) < 0.0;
        }
        return false;
    }
};

                                                                                        
inline double halfTurn(const town::Road& r, std::size_t i) {
    const glm::dvec2 p = r.pts[i];
    std::size_t before = i, after = i;
    while (before > 0 && r.pts[before] == p) --before;
    while (after + 1 < r.pts.size() && r.pts[after] == p) ++after;
    if (r.pts[before] == p || r.pts[after] == p) return 0.0;
    const glm::dvec2 a = glm::normalize(p - r.pts[before]);
    const glm::dvec2 b = glm::normalize(r.pts[after] - p);
    const double turn = std::atan2(a.x * b.y - a.y * b.x, glm::dot(a, b));
    return std::clamp(std::tan(turn * 0.5), -1.0, 1.0);                                   
}

                                                                                               
                                                                                              
                                                                       
inline std::vector<std::pair<double, double>> sidewalkRuns(const Near& near, const town::Road& r,
                                                           std::size_t i, double s) {
    const glm::dvec2 p = r.pts[i], q = r.pts[i + 1];
    const double hw = r.width * 0.5, sw = r.sidewalk, len = glm::length(q - p);
    const glm::dvec2 a = (q - p) / len, b(-a.y, a.x);
    const auto free = [&](double t) {
                                                                                   
        return !near.blocked(p + a * t + b * (s * (hw + sw * 0.5)), &r, sw + 0.8, sw * 0.5 + 0.3, true);
    };
    std::vector<std::pair<double, double>> out;
    const int n = int(std::ceil(len));
    int k = 0;
    while (k < n) {
        if (!free(k + 0.5)) {
            ++k;
            continue;
        }
        int e = k;
        while (e < n && free(e + 0.5)) ++e;
        const auto boundary = [&](double a, double b, bool state) {
            for (int i = 0; i < 7; ++i) {
                const double mid = (a + b) * 0.5;
                if (free(mid) == state) a = mid;
                else b = mid;
            }
            return (a + b) * 0.5;
        };
        const double start = k == 0 ? 0.0 : boundary(k - 0.5, k + 0.5, false);
        const double end = e == n ? len : boundary(e - 0.5, std::min(len, e + 0.5), true);
        out.push_back({start, end});
        k = e;
    }
    return out;
}

                                                                                           
                          
void addCorners(Ctx& c, const Near& near);
                                                                                           
void bulbJoins(Ctx& c, const Near& near, const town::Road& r);

}                             
