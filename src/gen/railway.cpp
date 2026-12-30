#include "gen/railway.hpp"
#include "gen/approach.hpp"
#include "gen/abutment_detail.hpp"
#include "gen/platform_detail.hpp"
#include "mesh.hpp"

#include <algorithm>
#include <cmath>

namespace gen {

namespace {

using town::kRailFloor;
using town::kRailHalf;
using town::kRailTrack;

const Surface kBank{Material::Ground};
const Surface kFormation{Material::Rock, {0.5f, 0.47f, 0.42f}};
const Surface kBallast{Material::Rock, {0.6f, 0.57f, 0.52f}};
const Surface kSleeper{Material::Concrete, {0.72f, 0.71f, 0.68f}};
const Surface kRail{Material::Aluminum, {0.42f, 0.4f, 0.38f}};
const Surface kDeck{Material::Concrete, {0.8f, 0.79f, 0.76f}};
const Surface kPier{Material::Concrete, {0.74f, 0.73f, 0.7f}};
const Surface kMast{Material::Aluminum, {0.55f, 0.57f, 0.58f}};
const Surface kWire{Material::Rubber, {0.15f, 0.15f, 0.15f}};
const Surface kDark{Material::Rubber, {0.02f, 0.02f, 0.02f}};
const Surface kPlatformTop{Material::Paving};
const Surface kPlatformEdge{Material::Concrete, {0.7f, 0.69f, 0.66f}};
const Surface kYellow{Material::TrimPaint, {0.85f, 0.7f, 0.1f}};
const Surface kBrick{Material::Brick, {0.6f, 0.34f, 0.27f}};
const Surface kGlass{Material::Glass, {0.3f, 0.36f, 0.42f}};
const Surface kRoof{Material::TrimPaint, {0.3f, 0.32f, 0.34f}};

constexpr float kBallastTop = 0.1f;                                
constexpr float kRailTop = 0.16f;                  
constexpr float kRailGauge = 1.435f;
constexpr float kFloor = -float(kRailFloor);
constexpr float kSoffit = kFloor - 2.2f;
constexpr double kSoffitHalf = kRailHalf * .8;
constexpr double kParapetIn = kRailHalf - .25;
constexpr float kWireHeight = 5.6f;
constexpr int kMastEvery = 3;                          

struct Ctx {
    const town::Plan& plan;
    const town::Railway& rail;
    glm::dvec2 origin;
    MeshBuilder& m;
    int lod;
    bool collide;                                              
    glm::dvec2 normal(std::size_t i) const { return rail.normalAt(i); }
                                                                              
    glm::vec3 at(std::size_t i, double off, double up) const {
        const glm::dvec2 p = rail.pts[i] + normal(i) * off - origin;
        return {float(p.x), float(double(rail.height[i]) + up), float(p.y)};
    }
    double groundAt(std::size_t i, double off) const { return plan.island().ground(rail.pts[i] + normal(i) * off); }
};

                                                                                            
                                                                    
void face(MeshBuilder& m, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec3 out) {
    glm::vec3 n = glm::cross(b - a, c - a);
    if (glm::dot(n, out) < 0.0f) std::swap(b, d), n = -n;
    const bool flat=std::abs(out.y)>.7f || (m.surface.material==Material::Rock && out.y>.3f);
    const bool ground=m.surface.material==Material::Ground;
    const float steep = glm::length(n) > 1e-9f ? 1.0f - glm::normalize(n).y : 0.0f;
    const auto uv = [&](glm::vec3 p) {
        return ground ? glm::vec2(steep,0.f) : flat ? glm::vec2(p.x,p.z) : glm::vec2(p.x+p.z,p.y);
    };
    m.quad(a, b, c, d, uv(a), uv(b), uv(c), uv(d));
}

                                                                                              
                                 
void strip(const Ctx& c, std::size_t i, std::size_t j, glm::dvec2 p0, glm::dvec2 p1, glm::dvec2 out) {
    const glm::dvec2 n = c.normal(i);
    const glm::vec3 o(float(n.x * out.x), float(out.y), float(n.y * out.x));
    face(c.m, c.at(i, p0.x, p0.y), c.at(j, p0.x, p0.y), c.at(j, p1.x, p1.y), c.at(i, p1.x, p1.y), o);
}

                                                                                             
                           
void boxAt(const Ctx& c, std::size_t i, glm::vec3 centre, glm::vec3 half, unsigned faces = kAllFaces) {
    const std::size_t first = c.m.size();
    c.m.box(centre, half, faces);
    const glm::dvec2 d = glm::normalize(c.rail.pts[c.rail.next(i)] - c.rail.pts[i]), n(-d.y, d.x);
    const glm::dvec2 o = c.rail.pts[i] - c.origin;
    std::vector<Vertex>& v = c.m.vertices();
    for (std::size_t k = first; k < v.size(); ++k) {                                                                       
        const glm::vec3 p = v[k].pos, q = v[k].normal;
        const glm::dvec2 w = o + n * double(p.x) + d * double(p.z);
        v[k].pos = {float(w.x), p.y + c.rail.height[i], float(w.y)};
        const glm::dvec2 wn = n * double(q.x) + d * double(q.z);
        v[k].normal = {float(wn.x), q.y, float(wn.y)};
    }
    for (std::size_t k = first; k + 2 < v.size(); k += 3) std::swap(v[k + 1], v[k + 2]);
}

// A rail section belongs to the centreline sample, independent of which
// neighbouring segment, cell or LOD emits the faces that meet there.
struct Bank {
    glm::vec3 edge[2], toe[2], base[2];
};

Bank bankAt(const Ctx& c, std::size_t i) {
    Bank b;
    const double h = c.rail.height[i];
    double low = std::min(h + kSoffit, c.groundAt(i, 0.));
    for (int k = 0; k < 2; ++k) {
        const double side = k ? 1. : -1.;
        const double drop = std::max(0., h + kFloor - c.groundAt(i, side * kRailHalf));
        const double off = side * (kRailHalf + 1.5 * drop + .4);
        const double y = std::min(h + kFloor, c.groundAt(i, off)) - .3;
        b.edge[k] = c.at(i, side * kRailHalf, kFloor);
        b.toe[k] = c.at(i, off, y - h);
        low = std::min(low, y);
    }
    // The ground triangles can dip below either toe between samples.
    for (int k = 0; k < 2; ++k) b.base[k] = {b.toe[k].x, float(low - 2.), b.toe[k].z};
    return b;
}

glm::vec3 endDirection(const Ctx& c, std::size_t i, float sign) {
    const auto n = c.normal(i);
    return sign * glm::vec3(float(n.y), 0.f, -float(n.x));
}

void bankEnd(const Ctx& c, std::size_t i, const Bank& b, float sign, bool meetsBridge) {
    const glm::vec3 out = endDirection(c, i, sign);
    c.m.surface = kPier;
    // The opening follows the deck's bevel exactly. There is no overlapping
    // pair of end faces inside the joint, even with asymmetric earthworks.
    const auto left = c.at(i, -kSoffitHalf, kSoffit), right = c.at(i, kSoffitHalf, kSoffit);
    face(c.m, b.base[0], b.toe[0], b.edge[0], left, out);
    face(c.m, b.base[1], b.toe[1], b.edge[1], right, out);
    face(c.m, left, right, b.base[1], b.base[0], out);
    if (!meetsBridge) face(c.m, b.edge[0], b.edge[1], right, left, out);
}

void bridgeEnd(const Ctx& c, std::size_t i, float sign, bool terminal) {
    const auto out = endDirection(c, i, sign);
    if (terminal)
        face(c.m, c.at(i, -kRailHalf, kFloor), c.at(i, kRailHalf, kFloor),
             c.at(i, kSoffitHalf, kSoffit), c.at(i, -kSoffitHalf, kSoffit), out);
    for (const double side : {-1., 1.}) {
        const double inner = side * kParapetIn, outer = side * kRailHalf;
        face(c.m, c.at(i, inner, kFloor), c.at(i, outer, kFloor),
             c.at(i, outer, kFloor + 1.), c.at(i, inner, kFloor + 1.), out);
    }
}

void foundation(const Ctx& c, std::size_t i, std::size_t j) {
    const auto& r = c.rail;
    const auto prev = (i + r.pts.size() - 1) % r.pts.size();
    const bool start = r.tunnel[prev], end = r.tunnel[r.next(j)];
    if (!r.bridge[i]) {
        const auto a = bankAt(c, i), b = bankAt(c, j);
        c.m.surface = kBank;
        for (int k = 0; k < 2; ++k) {
            const auto o = glm::vec2(c.normal(i)) * (k ? 1.f : -1.f);
            face(c.m, a.edge[k], b.edge[k], b.toe[k], a.toe[k], {o.x, .6f, o.y});
            face(c.m, a.toe[k], b.toe[k], b.base[k], a.base[k], {o.x, 0.f, o.y});
        }
        face(c.m, a.base[0], b.base[0], b.base[1], a.base[1], {0.f, -1.f, 0.f});
        if (start || r.bridge[prev]) bankEnd(c, i, a, -1.f, !start);
        if (end || r.bridge[j]) bankEnd(c, j, b, 1.f, !end);
        return;
    }
    c.m.surface = kDeck;
    for (const double side : {-1., 1.}) {
        const double outer = side * kRailHalf, inner = side * kParapetIn;
        strip(c, i, j, {outer, kFloor}, {side * kSoffitHalf, kSoffit}, {side, 0.});
        strip(c, i, j, {outer, kFloor}, {outer, kFloor + 1.}, {side, 0.});
        strip(c, i, j, {inner, kFloor}, {inner, kFloor + 1.}, {-side, 0.});
        strip(c, i, j, {outer, kFloor + 1.}, {inner, kFloor + 1.}, {0., 1.});
    }
    strip(c, i, j, {-kSoffitHalf, kSoffit}, {kSoffitHalf, kSoffit}, {0., -1.});
    if (start || !r.bridge[prev]) bridgeEnd(c, i, -1.f, start);
    if (end || !r.bridge[j]) bridgeEnd(c, j, 1.f, end);
}

void segment(const Ctx& c, std::size_t i) {
    const town::Railway& r = c.rail;
    const std::size_t j = r.next(i);
    const float floor = kFloor;
    c.m.surface = r.bridge[i] ? kDeck : kFormation;
    // Keep the exposed deck between the parapets. The two strips on the
    // approach meet their foot edges without buried deck faces or T-joints.
    strip(c, i, j, {-kParapetIn, floor}, {kParapetIn, floor}, {0., 1.});
    if (!r.bridge[i])
        for (const double side : {-1., 1.})
            strip(c, i, j, {side * kParapetIn, floor}, {side * kRailHalf, floor}, {0., 1.});
    foundation(c, i, j);
    c.m.surface = kBallast;
    for (const double t : {-kRailTrack, kRailTrack}) {
        strip(c, i, j, {t - 1.45, -kBallastTop}, {t + 1.45, -kBallastTop}, {0.0, 1.0});
        if (c.collide) continue;
        for (const double side : {-1.0, 1.0}) strip(c, i, j, {t + side * 1.45, -kBallastTop}, {t + side * 2.0, floor}, {side, 0.6});
    }
    if (c.collide || c.lod >= 2) return;
                                                    
    c.m.surface = kRail;
    for (const double t : {-kRailTrack, kRailTrack})
        for (const double side : {-1.0, 1.0}) {
            const double x = t + side * (kRailGauge * 0.5 + 0.035);
            strip(c, i, j, {x - 0.035, kRailTop}, {x + 0.035, kRailTop}, {0.0, 1.0});
            strip(c, i, j, {x - 0.035, 0.0}, {x - 0.035, kRailTop}, {-1.0, 0.0});
            strip(c, i, j, {x + 0.035, 0.0}, {x + 0.035, kRailTop}, {1.0, 0.0});
        }
    if (c.lod == 0) {
        c.m.surface = kSleeper;
        const float len = float(glm::length(r.pts[j] - r.pts[i])), rise = r.height[j] - r.height[i];
        for (const float t : {-float(kRailTrack), float(kRailTrack)})
            for (float z = 0.3f; z < len; z += 0.65f)
                boxAt(c, i, {t, -0.12f + rise * z / len, z}, {1.3f, 0.12f, 0.12f}, kAllFaces & ~kBottom);
    }
                                                                           
    c.m.surface = kWire;
    for (const double t : {-kRailTrack, kRailTrack}) {
        strip(c, i, j, {t - 0.02, kWireHeight}, {t + 0.02, kWireHeight}, {0.0, -1.0});
        strip(c, i, j, {t - 0.02, kWireHeight + 1.1}, {t + 0.02, kWireHeight + 1.1}, {0.0, -1.0});
    }
    if (i % kMastEvery == 0) {
        c.m.surface = kMast;
        for (const float side : {-1.0f, 1.0f}) {
            const float x = side * float(kRailHalf - 0.6);
            boxAt(c, i, {x, (floor + kWireHeight + 1.6f) * 0.5f, 0.0f}, {0.12f, (kWireHeight + 1.6f - floor) * 0.5f, 0.12f});
            boxAt(c, i, {side * float(kRailHalf - 0.6) * 0.5f, kWireHeight + 1.4f, 0.0f}, {float(kRailHalf - 0.6) * 0.5f, 0.06f, 0.06f});
        }
    }
}

                                                                                                   
                                                                                          
void platforms(const Ctx& c, std::size_t i, bool first, bool last) {
    const std::size_t j = c.rail.next(i);
    const float top = town::kPlatformUp, floor = kFloor - .1f;
    for (const double side : {-1., 1.}) {
        const double in = side * town::kPlatformIn, out = side * town::kPlatformOut;
        c.m.surface = kPlatformTop;
        strip(c, i, j, {in, top}, {out, top}, {0., 1.});
        c.m.surface = kPlatformEdge;
        strip(c, i, j, {in, top}, {in, floor}, {-side, 0.});
        // Cantilever above an underpass. On land the same end section is
        // shared by both neighbours, even where the terrain drops suddenly.
        const auto base = [&](std::size_t k) {
            const auto prev = (k + c.rail.pts.size() - 1) % c.rail.pts.size();
            if (c.rail.bridge[prev] || c.rail.bridge[k]) return c.at(k, out, floor);
            const double drop = c.groundAt(k, out) - .3 - c.rail.height[k];
            return c.at(k, out, std::min(double(floor), drop));
        };
        const auto a = base(i), b = base(j);
        const auto o = glm::vec2(c.normal(i) * side);
        face(c.m, c.at(i, out, top), c.at(j, out, top), b, a, {o.x, 0.f, o.y});
        face(c.m, c.at(i, in, floor), c.at(j, in, floor), b, a, {0.f, -1.f, 0.f});
        const auto cap = [&](std::size_t k, glm::vec3 foot, float sign) {
            face(c.m, c.at(k, in, top), c.at(k, out, top), foot, c.at(k, in, floor), endDirection(c, k, sign));
        };
        if (first) cap(i, a, -1.f);
        if (last) cap(j, b, 1.f);
        if (c.collide) continue;
        c.m.surface = kYellow;
        strip(c, i, j, {in + side * 0.35, top + 0.005}, {in + side * 0.6, top + 0.005}, {0.0, 1.0});
    }
}

                                                                                         
void stationBuildings(const Ctx& c, std::size_t i, int buildingSide) {
    const float top = town::kPlatformUp, mid = float(town::kPlatformIn + town::kPlatformOut) * 0.5f;
    for (const float side : {-1.0f, 1.0f}) {                                           
        c.m.surface = kMast;
        for (float z = -30.0f; z <= 30.0f; z += 15.0f) boxAt(c, i, {side * mid, top + 1.8f, z}, {0.1f, 1.8f, 0.1f});
        c.m.surface = kRoof;
        boxAt(c, i, {side * mid, top + 3.75f, 0.0f}, {2.6f, 0.15f, 31.0f});
    }
                                                                                           
    const float x = float(buildingSide) * float(town::kPlatformOut + 7.0), ground = float(c.groundAt(i, x) - double(c.rail.height[i]));
    const float base = std::min(ground - 0.5f, top);
    if (!c.collide) station::express([&](Surface s,float u,float y,float z,float w,float h,float d) {
        c.m.surface=s;
        boxAt(c,i,{u,y+top,z},{w,h,d});
    },x,mid,c.lod);
    c.m.surface = kBrick;
    boxAt(c, i, {x, (base + top + 7.0f) * 0.5f, 0.0f}, {6.5f, (top + 7.0f - base) * 0.5f, 16.0f});
    c.m.surface = kGlass;
    boxAt(c, i, {x - float(buildingSide) * 6.52f, top + 2.2f, 0.0f}, {0.04f, 1.6f, 12.0f});
    c.m.surface = kRoof;
    boxAt(c, i, {x, top + 7.15f, 0.0f}, {6.8f, 0.2f, 16.3f});
                                                                                    
    c.m.surface = kPlatformEdge;
    for (const float side : {-1.0f, 1.0f}) boxAt(c, i, {side * mid, top + 4.1f, 45.0f}, {1.6f, 4.1f, 2.2f});
    c.m.surface = kGlass;
    boxAt(c, i, {0.0f, top + 7.6f, 45.0f}, {mid, 0.6f, 1.3f});
    c.m.surface = kRoof;
    boxAt(c, i, {0.0f, top + 6.9f, 45.0f}, {mid, 0.12f, 1.4f});
}

void ticketMachine(const Ctx& c, const town::RailPlatform& p) {
    const glm::vec2 outward(p.right), along(-outward.y, outward.x);
    const glm::vec3 origin(float(p.machine.x - c.origin.x), float(p.machine.y), float(p.machine.z - c.origin.y));
    const std::size_t begin = c.m.size();
    c.m.surface = {Material::TrimPaint, {0.14f, 0.35f, 0.49f}};
    c.m.box({0.0f, 0.83f, 0.0f}, {0.42f, 0.83f, 0.26f});
    if (!c.collide) {
        c.m.surface = kDark;
        c.m.box({0.0f, 1.08f, -0.265f}, {0.34f, 0.24f, 0.015f});
        c.m.surface = {Material::Lamp, {0.32f, 0.74f, 1.0f}};
        c.m.box({0.0f, 1.17f, -0.285f}, {0.24f, 0.12f, 0.014f});
        c.m.surface = kYellow;
        c.m.box({0.0f, 1.48f, -0.265f}, {0.33f, 0.035f, 0.017f});
    }
    const auto transform = [&](glm::vec3 q) {
        const glm::vec2 xz = along * q.x + outward * q.z;
        return glm::vec3(xz.x, q.y, xz.y);
    };
    auto& vertices = c.m.vertices();
    for (std::size_t k = begin; k < vertices.size(); ++k) {
        vertices[k].pos = origin + transform(vertices[k].pos);
        vertices[k].normal = transform(vertices[k].normal);
    }
    for (std::size_t k = begin; k < vertices.size(); k += 3) std::swap(vertices[k + 1], vertices[k + 2]);
}

                                                                           
void pier(const Ctx& c, std::size_t i) {
    const town::Railway& r = c.rail;
    // Tile streets and ramps can appear after the track was graded.
    // Reserve the entire pier base, including clearance to the shoulders.
    const auto p=r.pts[i];
    const auto nearby=c.plan.roadsNear(p-24.,p+24.);
    for (const auto& ref : nearby.roads) {
        const auto& road=*ref.road;
        for (std::size_t k=1;k<road.pts.size();++k)
            if (town::segmentDistance(p,road.pts[k-1],road.pts[k])<road.halfCorridor()+4.5) return;
    }
    // Seat both ends inside their supports. Even on a grade break, the
    // 3.5% deck rises less than 13 cm over the pier's half-diagonal.
    const double g = std::min({c.groundAt(i, 0.), c.groundAt(i, -3.5), c.groundAt(i, 3.5)});
    const float top = kSoffit + .2f, bottom = float(g - 2. - double(r.height[i]));
    if (top - bottom < 1.f) return;
    c.m.surface = kPier;
    boxAt(c, i, {0.f, (top + bottom) * .5f, 0.f}, {3.2f, (top - bottom) * .5f, 1.1f});
}

                                                                                             
#include "gen/local_track.hpp"

void portal(const Ctx& c, std::size_t i, float side) {
    c.m.surface = kDeck;
    const float floor = -float(kRailFloor);
    for (const float x : {-1.0f, 1.0f}) boxAt(c, i, {x * 6.8f, floor + 5.0f, side * 0.8f}, {1.2f, 5.6f, 0.8f});
    boxAt(c, i, {0.0f, floor + 9.5f, side * 0.8f}, {8.0f, 1.2f, 0.8f});
    c.m.surface = kDark;                                
    boxAt(c, i, {0.0f, floor + 4.2f, -side * 3.0f}, {5.6f, 4.4f, 2.5f});
}

}              

void addRailway(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod, bool collide) {
    const auto first=out.size();
    localRailway(out,plan,cell,lod,collide);
    const town::Railway& rail = plan.railway();
    if (rail.empty()) {
        if (!collide) tintEmbankments(plan.island(),grid::cellOrigin(cell),out,first);
        return;
    }
    MeshBuilder m(out);
    const Ctx c{plan, rail, grid::cellOrigin(cell), m, lod, collide};
    const std::size_t n = rail.pts.size();
    const int half = int(town::kPlatform * 0.5 / rail.step);
    for (const town::RailStation& st : rail.stations) {
        const std::size_t i0 = std::size_t(std::lround(st.s / rail.step)) % n;
        for (int k = -half; k < half; ++k) {
            const std::size_t i = std::size_t((int(i0) + k + int(n)) % int(n));
            if (grid::cellAt(rail.pts[i].x, rail.pts[i].y) == cell) platforms(c, i, k == -half, k == half - 1);
        }
        if (grid::cellAt(rail.pts[i0].x, rail.pts[i0].y) == cell) stationBuildings(c, i0, st.side);
        if (lod < 2)
            for (const int side : {-1, 1}) {
                const auto p = rail.platform(st, side);
                if (grid::cellAt(p.machine.x, p.machine.z) == cell) ticketMachine(c, p);
            }
    }
    for (const std::uint32_t i : rail.segmentsIn(cell)) {
        if (grid::cellAt(rail.pts[i].x, rail.pts[i].y) != cell) continue;                                      
        const std::size_t j = rail.next(i);
                                                                                         
        if (!collide && rail.tunnel[j] && !rail.tunnel[i]) portal(c, i, -1.0f);
        if (!collide && rail.tunnel[i] && !rail.tunnel[j]) portal(c, j, 1.0f);
        if (rail.tunnel[i] || rail.tunnel[j]) continue;
        segment(c, i);
        if (rail.bridge[i] == 1 && rail.bridge[(i + n - 1) % n] == 1 && i % 2 == 0) pier(c, i);
    }
    if (!collide) tintEmbankments(plan.island(),c.origin,out,first);
}

}                  
