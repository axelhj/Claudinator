#pragma once

#include "gen/embankment.hpp"
#include "gen/terrain_mesh.hpp"
#include "../esplanade.hpp"
#include "gen/junction_grade.hpp"

#include <algorithm>
#include <limits>

namespace gen::roadparts {

inline void roadSpans(Ctx& c,const town::RoadNet& net,std::uint64_t id) {
    c.spans.clear();
    if (id<net.roads.size()) for (const auto& v:net.viaducts) if (v.road==id) c.spans.push_back(&v);
}

// A long motorway chord may cross several separate gullies. Clip the
// pavement to every support interval and omit fill only over the decks.
inline const town::Viaduct* deckBetween(const Ctx& c,double first,double last) {
    for (const auto* v:c.spans) if (v->s0<last && v->s1>first) return v;
    return nullptr;
}

inline double spanCut(const Ctx& c,double arc,double a,double b) {
    for (const auto* v:c.spans) if (v->s1>arc+a && v->s0<arc+b) b=deckCut(*v,arc,a,b);
    return b;
}

inline double stripLift(const Ctx& c,double s) {
    double gap=24.;
    for (const auto& span:c.spans) gap=std::min(gap,std::max(span->s0-s,s-span->s1));
    return c.lodLift()*glm::smoothstep(0.,24.,gap);
}
inline double stripHeight(const Ctx& c, const town::Road* graded, const town::Viaduct* deck,
                          const std::vector<JunctionGrade>* joins, double s, glm::dvec2 p, double lift) {
    const double extra=!c.lod || c.spans.empty() ? c.lodLift() : stripLift(c,s);
    if (!graded && !deck) {
        if (joins && std::any_of(joins->begin(),joins->end(),[&](const auto& j){return j.pass && j.weight(s)>0.;}))
            return junctionHeight(*joins,s,p,roadHeight(c.island,p)+lift+extra,c,extra);
        return c.street(p,lift)+(extra-c.lodLift());
    }
    if (deck && !graded && !deck->over(s) && c.spans.size()>1) {
        if (const auto* next=deckBetween(c,s,s)) deck=next;
    }
    const double g = graded ? graded->gradeAt(s) : roadHeight(c.island, p);
    const double base = (deck && !graded ? deck->top(s, g) : g) + lift;
    return joins ? junctionHeight(*joins,s,p,base+extra,c,extra) : base+extra;
}

inline std::vector<double> pavementOffsets(const Ctx& c, const town::Road& r, glm::dvec2 p, glm::dvec2 q) {
    const double half = r.width * 0.5;
    if (r.kind == RoadKind::Highway) return {-half, -1.5, 1.5, half};
    if (town::esplanade::divided(r)) {
        using namespace town::esplanade;
        if (curbside(r))
            return {-half,-11.5,-curbParallel,-8.,-curbEntry,-curbLane,-hedge,-walk,0.,
                    walk,hedge,curbLane,curbEntry,8.,curbParallel,11.5,half};
        return {-half,-lane,-verge,-7.,-parallelEdge,-benchEdge,-hedge,-walk,0.,
                walk,hedge,benchEdge,parallelEdge,7.,verge,lane,half};
    }
    if (r.grade || !c.surface || !c.surface->nearby(
            town::closestOnSegment(c.origin + grid::kCellSize * .5, p, q), glm::distance(p, q) + 24.))
        return {-half, 0., half};
    const int bands = int(std::ceil(half / 2.));
    std::vector<double> offsets;
    for (int j = -bands; j <= bands; ++j) offsets.push_back(half * j / bands);
    return offsets;
}

template<class Strip>
inline void walkEnd(Ctx& c,const Strip& s,double t,const std::vector<double>& h,glm::dvec2 facing) {
    c.m.surface=kKerb;
    const auto a=s.at(t,s.offsets[0]),b=s.at(t,s.offsets[1]);
    const double lowA=std::min(h[0]-kSkirtDepth,c.island.ground(a)-.22);
    const double lowB=std::min(h[1]-kSkirtDepth,c.island.ground(b)-.22);
    c.quad(c.local(a,lowA),c.local(b,lowB),c.local(b,h[1]+kKerbHeight),c.local(a,h[0]+kKerbHeight),
           {0,0},{1,0},{1,1},{0,1},{float(facing.x),0.f,float(facing.y)});
}

template<class Blocked, class Emit>
void splitRoadEdge(double start, double end, Blocked blocked, Emit emit) {
    const double middle = (start + end) * 0.5;
    const bool first = blocked(start), mid = blocked(middle), last = blocked(end);
    if (first == mid && mid == last) {
        emit(start, end, mid);
        return;
    }
    const auto boundary = [&](double a, double b, bool state) {
        for (int i = 0; i < 7; ++i) {
            const double probe = (a + b) * 0.5;
            if (blocked(probe) == state) a = probe;
            else b = probe;
        }
        return (a + b) * 0.5;
    };
    double from = start;
    if (first != mid) {
        const double cut = boundary(start, middle, first);
        emit(from, cut, first);
        from = cut;
    }
    if (mid != last) {
        const double cut = boundary(middle, end, mid);
        emit(from, cut, mid);
        from = cut;
    }
    emit(from, end, last);
}

inline void roadEdge(Ctx& c, glm::dvec2 a, glm::dvec2 b, double ya, double yb,
                     glm::vec3 outward, bool bank, bool walk, bool mouth, bool graded,
                     bool closeA, bool closeB, glm::dvec2 toeA = {}, glm::dvec2 toeB = {},
                     double limitA = 1e9, double limitB = 1e9) {
    // A branch occupies the entire opening. A vertical skirt here
    // would leave a collision wall running across the junction.
    if (bank && mouth && !walk) return;
    c.m.surface = walk ? kKerb : mouth ? kAsphalt : kRoadEdge;
    const double lowA = std::min(ya - kSkirtDepth, c.island.ground(a) - 0.22);
    const double lowB = std::min(yb - kSkirtDepth, c.island.ground(b) - 0.22);
    c.quad(c.local(a, lowA), c.local(b, lowB), c.local(b, yb), c.local(a, ya),
           {0, 0}, {1, 0}, {1, 1}, {0, 1}, outward);
    if (!bank || mouth) return;
    const auto foot = [&](glm::dvec2 p, double y, glm::dvec2 toe, double limit) {
        const double drop = graded ? std::max(0.0, y - c.island.ground(p)) : 0.0;
        if (toe == glm::dvec2(0)) toe = {outward.x, outward.z};
        double run=std::min(limit,bankRun(drop));
        if(c.rail && drop>.3) run=railLimit(*c.rail,p,toe,y,run);
        return p+toe*run;
    };
    const auto qa = foot(a, ya, toeA, limitA), qb = foot(b, yb, toeB, limitB);
    const double sink = 0.08 + c.lodLift();
    const auto footA = c.local(qa, c.island.ground(qa) - sink), footB = c.local(qb, c.island.ground(qb) - sink);
    roadparts::bank(c, a, b, ya, yb, qa, qb, graded);

    // Where a pass follows a convex ledge, a straight bank toe can
    // bridge a hollow. Close down to the actual triangulated ground as
    // well as the continuous surface, retaining the smooth bank normals.
    const auto length=glm::distance(qa,qb);
    if (graded && length>.01 && c.markings) {
        TerrainProbe terrain(c.island);
        const int steps=std::max(2,int(std::ceil(length/3.)));
        double low=std::min(footA.y,footB.y);
        for (int i=0;i<=steps;++i) {
            const auto q=glm::mix(qa,qb,double(i)/steps);
            low=std::min({low,c.island.ground(q),terrain.height(q)});
        }
        low-=.6+1.5*c.lod;
        const auto ua=c.bankUv(qa,footA.y+sink,true),ub=c.bankUv(qb,footB.y+sink,true);
        const glm::dvec2 flare=glm::dvec2(outward.x,outward.z)*.18;
        c.quad(footA,footB,c.local(qb+flare,low),c.local(qa+flare,low),ua,ub,ub,ua,{0,1,0});
    }

    const auto start=c.m.size();
    const auto cap=[&](glm::dvec2 p,double y,double low,glm::dvec2 q,glm::vec3 foot,glm::dvec2 facing) {
        const auto top=c.bankUv(p,y,graded),toe=c.bankUv(q,foot.y+sink,graded);
        const auto crest=c.local(p,y),base=c.local(p,low);
        if (glm::dot(glm::cross(foot-crest,base-crest),glm::vec3(facing.x,0.,facing.y))>=0.f)
            c.m.tri(crest,foot,base,top,toe,top);
        else c.m.tri(crest,base,foot,top,top,toe);
    };
    if (closeA) cap(a,ya,lowA,qa,footA,a-b);
    if (closeB) cap(b,yb,lowB,qb,footB,b-a);
    if (c.crests) for (auto k=start;k<c.m.size();k+=3) c.crests->push_back(k);
}

struct TerminalArm {
    const town::Road* road;
    glm::dvec2 along;
    double length, angle;
    bool forward;
    double cut = 0.0;

    glm::dvec2 left() const { return {-along.y, along.x}; }
};

struct TerminalJunction {
    glm::dvec2 node;
    std::vector<TerminalArm> arms;

    std::vector<std::pair<glm::dvec2, glm::dvec2>> corners;
};

inline bool findTerminalMouths(const Ctx& c, const Near& near, TerminalJunction& junction) {
    auto& arms = junction.arms;
    const auto node = junction.node;
    for (const town::Road* r : near.roads) {
        if (r->pts.size() < 2) continue;
        const auto vertex = std::find(r->pts.begin(), r->pts.end(), node);
        if (vertex == r->pts.end()) continue;
        if (r->dirt || (r->kind==RoadKind::Collector && r->width<5.) || near.hasBulb(r)) return false;
        // A road passing through the node has two mouths. Trim both
        // strips so their shared bend cannot cut across the junction.
        const bool through = vertex != r->pts.begin() && vertex != r->pts.end() - 1;
        if (through && (r->kind == RoadKind::Highway || r->sidewalk > 0.)) return false;
        if (through && std::abs(halfTurn(*r, std::size_t(vertex - r->pts.begin()), true))*r->width > kRoadPiece)
            return false;
        for (const bool forward : {false, true}) {
            if (forward ? vertex == r->pts.end() - 1 : vertex == r->pts.begin()) continue;
            const auto axis = vertex[forward ? 1 : -1] - node;
            const double len = glm::length(axis);
            if (len <= kRoadPiece) return false;
            const auto d = axis / len;
            arms.push_back({r, d, len, std::atan2(d.y, d.x), forward});
        }
    }
    if (arms.size() < 3) return false;
    std::sort(arms.begin(), arms.end(), [](const auto& a, const auto& b) { return a.angle < b.angle; });
    const auto cross = [](glm::dvec2 a, glm::dvec2 b) { return a.x * b.y - a.y * b.x; };
    for (std::size_t i = 0; i < arms.size(); ++i) {
        auto& a = arms[i];
        auto& b = arms[(i + 1) % arms.size()];
        const auto left = node + a.left() * (a.road->width * 0.5);
        const auto right = node - b.left() * (b.road->width * 0.5);
        double turn = b.angle - a.angle;
        if (i + 1 == arms.size()) turn += 2.0 * kPi;
        if (turn < 0.35) return false;
        if (turn >= kPi) {
            if (!c.owns(left) || !c.owns(right)) return false;
            junction.corners.emplace_back(left, right);
            continue;
        }
        const auto delta = right - left;
        const double sine = cross(a.along, b.along);
        const double ta = cross(delta, b.along) / sine, tb = cross(delta, a.along) / sine;
        if (ta < 0.0 || tb < 0.0) return false;
        a.cut = std::max(a.cut, ta);
        b.cut = std::max(b.cut, tb);
        const auto corner = left + a.along * ta;
        if (!c.owns(corner)) return false;
        junction.corners.emplace_back(corner, corner);
    }
    for (TerminalArm& a : arms) {
        a.cut += a.road->sidewalk > 0. ? 1. : 4.;
        const double room = a.road->sidewalk > 0. && a.road->pts.size() > 2 ? a.length - .25 : .5 * a.length;
        if (a.cut > kMaxTerminalTrim || a.cut >= room) return false;
        const double arc = town::arcLength(*a.road, node);
        const double mouth = arc + (a.forward ? a.cut : -a.cut);
        if (near.deckOf(a.road, std::min(arc, mouth), std::max(arc, mouth))) return false;

        for (const double sign : {-1.0, 1.0})
            if (!c.owns(node + a.along * (a.cut + kRoadPiece) + sign * a.left() * a.road->halfCorridor()))
                return false;
    }
    return true;
}

inline std::vector<TerminalJunction> terminalJunctions(const Ctx& c, const Near& near) {
    std::vector<TerminalJunction> junctions;
    for (const town::Road* r : near.roads) {
        if (r->kind != RoadKind::Highway || !r->grade) continue;
        for (const auto node : {r->pts.front(), r->pts.back()}) {
            if (!c.owns(node) || std::any_of(junctions.begin(), junctions.end(), [&](const auto& j) { return j.node == node; }))
                continue;
            TerminalJunction junction{node, {}, {}};
            if (!findTerminalMouths(c, near, junction)) continue;
            // A fan requires an exact, complete star. Rounded junction
            // keys can collect extra arms a fraction of a millimetre away.
            if (!c.lod && std::any_of(near.roads.begin(),near.roads.end(),[&](const auto* other) {
                return std::any_of(other->pts.begin(),other->pts.end(),[&](auto p) {
                    return p!=node && glm::length(p-node)<.025;
                });
            })) continue;
            junctions.push_back(std::move(junction));
        }
    }
    return junctions;
}

inline glm::dvec2 terminalTrim(const std::vector<TerminalJunction>& junctions, const town::Road& road, glm::dvec2 node) {
    glm::dvec2 trim(0.0);
    for (const auto& junction : junctions) {
        if (junction.node != node) continue;
        for (const TerminalArm& a : junction.arms)
            if (a.road == &road) trim[a.forward ? 0 : 1] = a.cut;
    }
    return trim;
}

inline void addTerminalPavement(Ctx& c, const Near& near, const TerminalJunction& junction) {
    const auto node = junction.node;
    const double level = town::roadHeight(c.island, node) + liftOf(RoadKind::Highway) + c.lodLift();
    std::vector<std::vector<std::pair<glm::dvec2, double>>> mouths;
    for (const TerminalArm& a : junction.arms) {
        auto arm = c;
        if (a.road->highwayRoute()) arm.lod = 0;
        const auto joins = junctionGrades(arm, near, *a.road);
        const double arc = town::arcLength(*a.road, node) + (a.forward ? a.cut : -a.cut);
        const auto* deck = near.deckOf(a.road, arc, arc);
        const double lift = liftOf(a.road->kind) + town::kLayerLift * a.road->layer;
        auto& mouth = mouths.emplace_back();
        for (const double offset : pavementOffsets(arm, *a.road, node, node + a.along * a.length)) {
            const auto p = node + a.along * a.cut + a.left() * offset;
            const double height = stripHeight(arm, a.road->grade ? a.road : nullptr, deck, &joins, arc, p, lift);
            mouth.emplace_back(p, height);
        }
    }
    std::vector<std::size_t> fan;
    const auto fill = [&](const auto& a, const auto& b) {
        const auto uv = [&](glm::dvec2 p) { return glm::vec2(p - node) + glm::vec2(kJunctionUv, 0.0f); };
        c.m.surface = kAsphalt;
        const auto start = c.m.size();
        c.m.tri(c.local(node, level), c.local(b.first, b.second), c.local(a.first, a.second),
                uv(node), uv(b.first), uv(a.first));
        if (c.m.size() > start) fan.push_back(start);
    };
    for (std::size_t i = 0; i < mouths.size(); ++i) {
        const auto& mouth = mouths[i];
        for (std::size_t k = 1; k < mouth.size(); ++k) fill(mouth[k - 1], mouth[k]);
        const std::size_t next = (i + 1) % mouths.size();
        const auto& a = junction.arms[i];
        const auto& b = junction.arms[next];
        const auto& [left, right] = junction.corners[i];
        const double u = glm::dot(left - node, a.along), v = glm::dot(right - node, b.along);
        double leftY = glm::mix(level, mouth.back().second, u / a.cut);
        double rightY = glm::mix(level, mouths[next].front().second, v / b.cut);
        if (left == right) {
            const double areaA = (a.cut - u) * a.road->width, areaB = (b.cut - v) * b.road->width;
            leftY = rightY = glm::mix(leftY, rightY, areaA / (areaA + areaB));
        }
        const bool bank = a.road->sidewalk == 0.0 && b.road->sidewalk == 0.0;
        const auto side = [&](const auto& p, const auto& q) {
            if (p.first == q.first) return;
            fill(p, q);
            if (c.lod == 2) return;
            const auto outward = glm::normalize(q.first - p.first);
            roadEdge(c, p.first, q.first, p.second, q.second, {float(outward.y), 0.0f, float(-outward.x)},
                     bank, false, false, true, false, false);
        };
        const std::pair l{left, leftY}, r{right, rightY};
        side(mouth.back(), l);
        side(l, r);
        side(r, mouths[next].front());
    }
    // The junction is one continuous surface. Blend only the asphalt fan
    // so small shoulder triangles don't leave dark wedges across it.
    auto& vertices = c.m.vertices();
    const auto weighted = [&](std::size_t i) {
        const auto p = vertices[i].pos;
        return glm::cross(vertices[i + 1].pos - p, vertices[i + 2].pos - p);
    };
    glm::vec3 sum(0.f);
    for (auto i : fan) sum += weighted(i);
    if (sum.y <= 1e-5f) return;
    for (std::size_t k = 0; k < fan.size(); ++k) {
        const auto i = fan[k], next = fan[(k + 1) % fan.size()];
        vertices[i].normal = glm::normalize(sum);
        const auto edge = weighted(i) + weighted(next);
        if (edge.y > 1e-5f) vertices[i + 1].normal = vertices[next + 2].normal = glm::normalize(edge);
    }
}

}
