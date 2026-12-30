#include "gen/viaduct.hpp"
#include "gen/approach.hpp"
#include "gen/abutment_detail.hpp"

#include "gen/road_parts.hpp"
#include "gen/terrain_mesh.hpp"
#include "mesh.hpp"
#include "mountain_grade.hpp"
#include "urban_flyovers.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace gen {
namespace {

using town::kDeckDepth;

const Surface kWall{Material::Concrete, {0.78f, 0.77f, 0.74f}};
const Surface kSoffit{Material::Concrete, {0.62f, 0.62f, 0.6f}};
const Surface kBarrier{Material::Concrete, {0.88f, 0.87f, 0.84f}};
const Surface kPole{Material::Aluminum, {0.55f, 0.57f, 0.6f}};
const Surface kLamp{Material::TrimPaint, {0.2f, 0.2f, 0.22f}};
const Surface kPylon{Material::Concrete, {0.86f, 0.85f, 0.82f}};
const Surface kStay{Material::Aluminum, {0.82f, 0.83f, 0.85f}};
constexpr int kStays = 12;                                                 
constexpr double kStayFirst = 30.0, kStayStep = 20.0;                                    
constexpr double kSink = 0.3;                                                         
constexpr double kSlab = 0.6;                                                        
constexpr double kMedianGap = 15.0;                                                
constexpr double kPoleEvery = 48.0, kPoleHeight = 10.0, kArm = 2.4;
constexpr double kGirders[4] = {-9.5, -3.5, 3.5, 9.5};

                                                    
using Profile = std::vector<glm::dvec2>;
const Profile kJersey{{-0.3, -0.05}, {0.3, -0.05}, {0.3, 0.08}, {0.2, 0.33}, {0.1, 0.81}, {-0.1, 0.81}, {-0.2, 0.33}, {-0.3, 0.08}};
                                                                                   
const Profile kParapet{{-0.42, -0.05}, {0.0, -0.05}, {0.0, 1.0}, {-0.25, 1.0}, {-0.3, 0.3}, {-0.42, 0.08}};
const Profile kParapetLow{{-0.3, -0.05}, {0.0, -0.05}, {0.0, 1.0}, {-0.3, 1.0}};

                                                                                        
struct Station {
    double s;
    glm::dvec2 c, n;
    double room[2]{18.,18.};
    glm::dvec2 along() const { return glm::normalize(glm::dvec2(n.y, -n.x)); }
};

std::vector<Station> stations(const town::Road& r, const town::Viaduct& v) {
    std::vector<Station> out;
    const double from = v.localSpan() ? v.s0 - kRoadPiece : 0.;
    const double to = v.localSpan() ? v.s1 + kRoadPiece : std::numeric_limits<double>::infinity();
    double arc = 0.;
    for (std::size_t i = 0; i + 1 < r.pts.size() && arc < to; ++i) {
        const auto d = r.pts[i + 1] - r.pts[i];
        const double len = glm::length(d);
        if (len > 1e-9 && arc + len >= from) {
            const auto sides = roadparts::roadSides(r, i, len);
            const auto add = [&](double t) {
                if (arc + t >= from && arc + t <= to)
                    out.push_back({arc + t, r.pts[i] + d * (t / len), sides.at(t)});
            };
            if (out.empty()) add(0.);
            // Match the roadway sampling and explicitly split at the two
            // abutments, even when either is just beyond a snapped node.
            double start = 0.;
            for (double next = kRoadPiece; start < len - 1e-6; next += kRoadPiece) {
                const double stop = std::min(len, next);
                while (start < stop - 1e-6) {
                    start = roadparts::deckCut(v, arc, start, stop);
                    add(start);
                }
            }
        }
        arc += len;
    }
    return out;
}

#include "gen/ridge_finish.hpp"
#include "gen/ridge_pier.hpp"

struct Builder {
    const town::Plan& plan;
    const town::Viaduct& v;
    grid::CellCoord cell;
    glm::dvec2 origin;
    int lod;
    double halfWidth;
    MeshBuilder m;
    bool city=false,ridge=false;

    glm::vec3 local(glm::dvec2 p, double y) const { return {float(p.x - origin.x), float(y), float(p.y - origin.y)}; }
    double top(const Station& q, double off) const {
        const auto& road = plan.roads().roads[v.road];
        const double pavement = road.grade ? road.gradeAt(q.s)
            : v.top(q.s,roadHeight(plan.island(),q.c + q.n*off));
        const double lift = roadparts::liftOf(road.kind) + town::kLayerLift*road.layer;
        return pavement+lift;
    }
    double ground(glm::dvec2 p) const { return plan.island().ground(p) - kSink; }
    bool owns(glm::dvec2 p) const { return grid::cellAt(p.x, p.y) == cell; }
    void quad(glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec3 facing) {
        const glm::vec2 ta(0, 0), tb(glm::length(b - a), 0), tc(tb.x, glm::length(c - b)), td(0, glm::length(d - a));
        if (glm::dot(glm::cross(b - a, c - a), facing) >= 0.0f) m.quad(a, b, c, d, ta, tb, tc, td);
        else m.quad(a, d, c, b, ta, td, tc, tb);
    }
    static glm::vec3 flat(glm::dvec2 d, double y = 0.0) { return {float(d.x), float(y), float(d.y)}; }

                                                                                          
    void sweep(const Profile& pr, double u0, const Station& a, const Station& b, bool down = false) {
        glm::dvec2 mid(0.0);
        for (const glm::dvec2 p : pr) mid += p / double(pr.size());
        const glm::dvec2 n = glm::normalize(a.n + b.n);
        for (std::size_t i = 0; i < pr.size(); ++i) {
            const glm::dvec2 p = pr[i], q = pr[(i + 1) % pr.size()];
            glm::dvec2 f(q.y - p.y, p.x - q.x);
            if (glm::dot(f, (p + q) * 0.5 - mid) < 0.0) f = -f;
            if (!down && f.y < -0.5 * glm::length(f)) continue;
            const auto at = [&](const Station& st, glm::dvec2 o) { return local(st.c + st.n * (u0 + o.x), top(st, u0 + o.x) + o.y); };
            quad(at(a, p), at(a, q), at(b, q), at(b, p), flat(n * f.x, f.y));
        }
    }
                                                 
    void cap(const Profile& pr, double u0, const Station& q, glm::dvec2 dir) {
        const auto at = [&](glm::dvec2 o) { return local(q.c + q.n * (u0 + o.x), top(q, u0 + o.x) + o.y); };
        for (std::size_t i = 1; i + 1 < pr.size(); ++i) {
            const glm::vec3 a = at(pr[0]), b = at(pr[i]), c = at(pr[i + 1]);
            if (glm::dot(glm::cross(b - a, c - a), flat(dir)) >= 0.0f) m.tri(a, b, c, {0, 0}, {1, 0}, {1, 1});
            else m.tri(a, c, b, {0, 0}, {1, 1}, {1, 0});
        }
    }
                                                                                          
    void box(glm::dvec2 c, glm::dvec2 a, glm::dvec2 n, double ha, double hn, double y0, double y1, bool bottom) {
        const glm::dvec2 corner[4] = {c - a * ha - n * hn, c + a * ha - n * hn, c + a * ha + n * hn, c - a * ha + n * hn};
        for (int i = 0; i < 4; ++i) {
            const glm::dvec2 p = corner[i], q = corner[(i + 1) % 4];
            quad(local(p, y0), local(q, y0), local(q, y1), local(p, y1), flat((p + q) * 0.5 - c));
        }
        quad(local(corner[0], y1), local(corner[1], y1), local(corner[2], y1), local(corner[3], y1), {0, 1, 0});
        if (bottom) quad(local(corner[0], y0), local(corner[1], y0), local(corner[2], y0), local(corner[3], y0), {0, -1, 0});
    }
                                                      
    void column(glm::dvec2 p, double r, double y0, double y1) {
        const int sides = lod == 2 ? 4 : 8;
        for (int i = 0; i < sides; ++i) {
            const double t0 = 6.2831853 * i / sides, t1 = 6.2831853 * (i + 1) / sides;
            const glm::dvec2 d0(std::cos(t0), std::sin(t0)), d1(std::cos(t1), std::sin(t1));
            quad(local(p + d0 * r, y0), local(p + d1 * r, y0), local(p + d1 * r, y1), local(p + d0 * r, y1), flat(d0 + d1));
        }
    }

                                                                                            
    double endDepth() const { return v.river && v.pylons.empty() ? kDeckDepth : kSlab; }
    void deckPiece(const Station& a,const Station& b,glm::dvec2 opening) {
        const double hw=halfWidth;
        const double beam=lod==2 ? kDeckDepth : endDepth();
        const auto depth=[&](const Station& q) {
            if (std::abs(q.s-opening.x)>1.e-6 && std::abs(q.s-opening.y)>1.e-6) return beam;
            return endDepth();
        };
        const double da=depth(a),db=depth(b);
        m.surface=kWall;
        for (double side:{-1.,1.}) {
            const auto p=a.c+a.n*(side*hw),q=b.c+b.n*(side*hw);
            const double pt=top(a,side*hw),qt=top(b,side*hw);
            const auto out=flat(glm::normalize(a.n+b.n)*side);
            if (ridge) ridgeFascia(*this,p,q,pt,qt,out);
            else quad(local(p,pt-da),local(q,qt-db),local(q,qt),local(p,pt),out);
        }
        m.surface=kSoffit;
        const auto under=[&](const Station& q,double u,double d) { return local(q.c+q.n*u,top(q,u)-d); };
        quad(under(a,-hw,da),under(a,hw,da),under(b,hw,db),under(b,-hw,db),{0,-1,0});
        if (town::engineeredPass(plan.roads().roads[v.road])) {
            const auto seat=[&](const Station& q,glm::dvec2 end) {
                m.surface=kWall;
                quad(under(q,-hw,0.),under(q,hw,0.),under(q,hw,kSlab),under(q,-hw,kSlab),flat(end));
                ridgeAbutment(*this,q,end);
                m.surface=kSoffit;
            };
            if (std::abs(a.s-v.s0)<1.e-6) seat(a,a.c-b.c);
            if (std::abs(b.s-v.s1)<1.e-6) seat(b,b.c-a.c);
        }
        if (lod==2 || (v.river && v.pylons.empty())) return;
        // A two-lane bridge is too narrow for the four motorway beams.
        // Carry two girders inside the cap instead of leaving an air gap.
        const auto girder=[&](double g) {
            sweep({{-.3, -kDeckDepth}, {.3, -kDeckDepth}, {.3, -kSlab}, {-.3, -kSlab}}, g, a, b, true);
        };
        if (hw<4.6) {
            girder(-hw*.51);
            girder(hw*.51);
        } else for (double g:kGirders) if (std::abs(g)+.3<=hw) girder(g);
    }

    void pier(const town::Road& r, double s) {
        const Station q = stationAt(r, s);
        if (!owns(q.c)) return;
        if (town::engineeredPass(r)) {
            ridgePier(*this,q);
            return;
        }
        const glm::dvec2 a = q.along(), n = q.n;
        const bool seats=city && lod<2;
        const double soffit=top(q,0.)-kDeckDepth;
        const double capTop=seats ? soffit-.18 : soffit,capBottom=capTop-1.1;
        m.surface = kWall;
        // The same builder carries four-lane highways and narrow country
        // roads. Keep the cap and its columns under the actual bridge.
        const double reach = std::max(town::kColumnRadius, halfWidth - 1.);
        box(q.c, a, n, .8, reach, capBottom, capTop, true);
        if (seats) {
            // Carry each girder across an individual elastomer bearing.
            // Keep the cap and the pads within the same clear span.
            const auto bearing=[&](double g) {
                const auto p=q.c+n*g;
                m.surface={Material::Rubber,{.13f,.145f,.16f}};
                box(p,a,n,.61,.45,capTop-.02,soffit+.02,false);
                m.surface=kPole;
                box(p,a,n,.68,.49,soffit-.065,soffit+.016,true);
            };
            if (halfWidth<4.6) {
                bearing(-halfWidth*.51);
                bearing(halfWidth*.51);
            } else for (double g:kGirders) if (std::abs(g)+.3<=halfWidth) bearing(g);
            m.surface=kSoffit;
            box(q.c,a,n,.84,reach+.04,capTop-.29,capTop-.17,true);
            m.surface=kWall;
        }
        for (const double off : town::kPierColumns) {
            if (std::abs(off) + town::kColumnRadius > reach) continue;
            const glm::dvec2 p = q.c + n * off;
            const auto foot=ground(p);
            if (foot>=capBottom) continue;
            if (seats && capBottom-foot>2.65) {
                m.surface=kSoffit;
                box(p,a,n,.94,.96,foot-.22,foot+.88,false);
                m.surface=kWall;
                box(p,a,n,.79,.81,foot+.86,foot+1.06,false);
                column(p,town::kColumnRadius,foot+1.,capBottom-.22);
                box(p,a,n,.77,1.16,capBottom-.29,capBottom+.015,true);
            } else column(p,town::kColumnRadius,foot,capBottom);
        }
    }

                                                                                           
                                                                                           
    void pylon(const town::Road& r, double s) {
        const Station q = stationAt(r, s);
        if (!owns(q.c)) return;
        const glm::dvec2 a = q.along(), n = q.n;
        const double deck = top(q, 0.0), head = deck + (v.river ? std::min(92.,(v.a1-v.a0)*.25) : town::kPylonHeight), hw = r.width * 0.5, leg = hw + 3.0;
        m.surface = kPylon;
        for (const double side : {-1.0, 1.0}) {
            const glm::dvec2 p = q.c + n * (side * leg);
            box(p, a, n, 2.6, 2.0, ground(p), deck, false);
            box(p, a, n, 1.8, 1.4, deck, head, false);
        }
        box(q.c, a, n, 2.2, leg - 1.4, deck - kDeckDepth - 3.0, deck - kDeckDepth, true);
        box(q.c, a, n, 1.6, leg - 1.4, head - 14.0, head - 10.0, true);
        if (lod == 2) return;
        m.surface = kStay;
        for (const double dir : {-1.0, 1.0})
            for (int k = 0; k < kStays; ++k) {
                const Station d = stationAt(r, s + dir * (v.river ? std::min(.34*(v.a1-v.a0),v.ramp)*(k+1)/kStays : kStayFirst + k * kStayStep));
                const double y = head - 2.0 - (kStays - 1 - k) * 2.4;                             
                for (const double side : {-1.0, 1.0})
                    stay(local(q.c + n * (side * (leg - 1.4)) + a * (dir * 1.8), y),
                         local(d.c + d.n * (side * (hw + 0.2)), top(d, side * hw) + 0.2), 0.09);
            }
    }
                                                
    void stay(glm::vec3 p, glm::vec3 q, float radius) {
        const glm::vec3 d = glm::normalize(q - p);
        const glm::vec3 u = glm::normalize(glm::cross(d, glm::vec3(0.0f, 1.0f, 0.0f))), w = glm::cross(u, d);
        const glm::vec3 o[4] = {u * radius, w * radius, -u * radius, -w * radius};
        for (int i = 0; i < 4; ++i) {
            const glm::vec3 a = o[i], b = o[(i + 1) % 4];
            quad(p + a, q + a, q + b, p + b, a + b);
        }
    }

    void pole(const Station& q) {
        if (!owns(q.c)) return;
        const glm::dvec2 a = q.along(), n = q.n;
        const double base = top(q, 0.0) + 0.81, head = top(q, 0.0) + kPoleHeight;
        m.surface = kPole;
        box(q.c, a, n, 0.1, 0.1, base, head, false);
        box(q.c, a, n, 0.06, kArm, head - 0.15, head - 0.05, true);
        m.surface = kLamp;
        for (const double side : {-1.0, 1.0}) box(q.c + n * (side * kArm), a, n, 0.18, 0.35, head - 0.3, head - 0.1, true);
    }

    static Station stationAt(const town::Road& r, double s) {
        double at = 0.0;
        for (std::size_t k = 1; k < r.pts.size(); ++k) {
            const double len = glm::length(r.pts[k] - r.pts[k - 1]);
            if (len <= 1e-6) continue;
            if (at + len >= s || k + 1 == r.pts.size()) {
                const glm::dvec2 d = (r.pts[k] - r.pts[k - 1]) / len;
                return {s, r.pts[k - 1] + d * std::clamp(s - at, 0.0, len), {-d.y, d.x}};
            }
            at += len;
        }
        return {s, r.pts.front(), {0.0, 1.0}};
    }
};

#include "gen/viaduct_fill.hpp"

}              

static void buildViaducts(std::vector<Vertex>& out,const town::Plan& plan,grid::CellCoord cell,int lod,bool collision) {
    const auto first=out.size();
    FillClearance space(plan,cell);
    for (const town::Viaduct& v : plan.roads().viaducts) {
        const town::Road& r = plan.roads().roads[v.road];
        if (!plan.roads().near(v.road, grid::cellOrigin(cell) + grid::kCellSize * 0.5, grid::kCellSize)) continue;
        if (!town::spanInCell(r,v,cell)) continue;
        auto st = stations(r, v);
        if (st.empty()) continue;
        const double len = st.back().s, hw = r.width * 0.5;
        // The steep pass already has a rock seat at either end. Carry
        // the deck the full distance instead of dropping a curtain of
        // retaining wall all the way down into the gorge.
        const auto opening=town::engineeredPass(r) ? glm::dvec2(v.s0,v.s1) : roadOpening(v,st);
        bool limited=false;
        RampSample last;
        const auto start=out.size();
        Builder b{plan, v, cell, grid::cellOrigin(cell), lod, hw, MeshBuilder(out)};
        b.ridge=!collision && lod<2 && town::engineeredPass(r);
        b.city=v.crossing && !town::engineeredPass(r) && town::flyovers::business(plan.metro().district(st[st.size()/2].c));
        const auto median = [&](double s) {
            if ((v.localSpan() && (r.kind != town::RoadKind::Highway || !v.over(s))) ||
                s < kMedianGap || s > len - kMedianGap) return false;
            return std::none_of(v.junctions.begin(), v.junctions.end(), [&](double j) { return std::abs(j - s) < kMedianGap; });
        };
        for (std::size_t k = 1; k < st.size(); ++k) {
            const Station &a = st[k - 1], &e = st[k];
            const double mid = (a.s + e.s) * 0.5;
            if (!b.owns((a.c + e.c) * 0.5)) continue;
            const glm::dvec2 dir = e.c - a.c;
            if (lod < 2 && median(mid)) {
                b.m.surface = kBarrier;
                b.sweep(kJersey, 0.0, a, e);
                if (!median(a.s - 0.5)) b.cap(kJersey, 0.0, a, -dir);
                if (!median(e.s + 0.5)) b.cap(kJersey, 0.0, e, dir);
            }
            if (!v.over(mid)) continue;
            if (mid>opening.x && mid<opening.y) b.deckPiece(a,e,opening);
            else {
                if (!limited) { slopeLimits(st,hw); limited=true; }
                roadRamp(b,a,e,opening,space,last);
            }
            b.m.surface = kBarrier;
            for (const double side : {-1.0, 1.0}) {
                Profile p = lod == 2 ? kParapetLow : kParapet;
                if (side < 0.0)
                    for (glm::dvec2& q : p) q.x = -q.x;
                b.sweep(p, side * hw, a, e);
                if (b.ridge && !lod) ridgeStud(b,a,e,side);
                if (!v.over(a.s - 0.5)) b.cap(p, side * hw, a, -dir);
                if (!v.over(e.s + 0.5)) b.cap(p, side * hw, e, dir);
            }
        }
        for (const double s : v.piers) b.pier(r, s);
        for (const double s : v.pylons) b.pylon(r, s);
        if (lod < 2)
            for (double s = kPoleEvery * 0.5; s < len - kMedianGap; s += kPoleEvery)
                if (median(s)) b.pole(Builder::stationAt(r, s));
        if (b.ridge) ridgeTint(b,start);
    }
    tintEmbankments(plan.island(),grid::cellOrigin(cell),out,first);
}

void addViaducts(std::vector<Vertex>& out,const town::Plan& plan,grid::CellCoord cell,int lod) {
    buildViaducts(out,plan,cell,lod,false);
}

void addViaductColliders(std::vector<Vertex>& out,const town::Plan& plan,grid::CellCoord cell) {
    buildViaducts(out,plan,cell,0,true);
}

}                  
