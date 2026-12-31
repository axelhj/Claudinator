#include "gen/road_mesh.hpp"
#include "gen/dirt_surface.hpp"
#include "mountain_grade.hpp"
#include "gen/road_bend.hpp"
#include "gen/pass_guard.hpp"
#include "gen/sidewalk_fill.hpp"
#include "gen/junction_layout.hpp"
#include "mesh.hpp"
#include "rng.hpp"
#include <algorithm>
#include <array>
#include <functional>
#include <optional>
#include <cmath>
namespace gen {
namespace roadparts {
namespace {
enum class Band : std::uint8_t { None, Road, Walk };
struct Strip {
    glm::dvec2 o, a;
    double len;
    std::vector<double> offsets;                      
    std::vector<Band> bands;                           
    double lift = 0.0;
    bool caps = false;                                                                      
    std::array<double, 2> mitre{}, inner{};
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
    RoadSides sides{};
    glm::dvec2 bank0{1e9}, bank1{1e9};
    const dirt::Profile* soil=nullptr;
    Taper taper{};
    glm::dvec2 b() const { return {-a.y, a.x}; }
    glm::dvec2 at(double t, double s) const {
        const double offset = taper.offset(t, s, len, offsets.back());
        if (median > 0. || deck) return o + a * t + sides.at(t) * offset;
        if (bank[0] && bank[1]) {
            // The outside rounds off. The inside lines still need to meet,
            // without projecting one stripe across the opposite carriageway.
            const double start = mitre[0] * s > 0. ? inner[0] : mitre[0];
            const double end = mitre[1] * s < 0. ? inner[1] : mitre[1];
            // Keep each mouth perpendicular and recover the original
            // section before the strip can cross a cell boundary.
            double shift = glm::mix(start, end, t / len);
            if (trimStart > 0.) shift *= std::clamp((t - trimStart) / kRoadPiece, 0., 1.);
            if (trimEnd > 0.) shift *= std::clamp((len - trimEnd - t) / kRoadPiece, 0., 1.);
            t += shift * s;
        } else if (t <= 1e-9) t += mitre[0] * s;
        else if (t >= len - 1e-9) t += mitre[1] * s;
        return o + a * t + b() * offset;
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
    if (s.soil) c.m.windowId=s.soil->tag();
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
    if (s.soil) c.m.windowId=0;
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
                const double ya = glm::mix(h0[k], h1[k], (a - t0) / (t1 - t0));
                const double yb = glm::mix(h0[k], h1[k], (b - t0) / (t1 - t0));
                const auto pa = glm::mix(p0, p1, (a - t0) / (t1 - t0));
                const auto pb = glm::mix(p0, p1, (b - t0) / (t1 - t0));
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
}

void walkEnd(Ctx& c,const Strip& s,double t,const std::vector<double>& h,glm::dvec2 facing) {
    c.m.surface=kKerb;
    const auto a=s.at(t,s.offsets[0]),b=s.at(t,s.offsets[1]);
    const double lowA=std::min(h[0]-kSkirtDepth,c.island.ground(a)-.22);
    const double lowB=std::min(h[1]-kSkirtDepth,c.island.ground(b)-.22);
    c.quad(c.local(a,lowA),c.local(b,lowB),c.local(b,h[1]+kKerbHeight),c.local(a,h[0]+kKerbHeight),
           {0,0},{1,0},{1,1},{0,1},{float(facing.x),0.f,float(facing.y)});
}
void emitStrip(Ctx& c, const Strip& s, const std::vector<Line>& lines = {}) {
    if (s.len <= 0.0) return;
    const int pieces = int(std::ceil((s.len-(s.caps ? s.trimEnd : 0.)) / kRoadPiece - 1e-9));
    const auto section = [&](double t) {
        std::vector<double> h(s.offsets.size());
        const auto sample=[&](std::size_t k) {
            return stripHeight(c, s.graded, s.deck, s.joins, s.s + t, s.at(t, s.offsets[k]), s.lift);
        };
        if (s.soil) {
            // Interpolate the original three samples. Extra tyre strips
            // must not introduce new terrain peaks, particularly at joins.
            const auto profile=s.soil->at(s.at(t,0.),s.s+t);
            const double centre=sample(h.size()/2);
            h.front()=sample(0);
            h.back()=sample(h.size()-1);
            for (std::size_t k=1;k+1<h.size();++k) {
                const double x=s.offsets[k];
                const double edge=x<0. ? h.front() : h.back();
                h[k]=glm::mix(centre,edge,std::abs(x)/profile.half)+profile.height(x);
            }
        } else for (std::size_t k=0;k<h.size();++k) h[k]=sample(k);
        return h;
    };
    for (int k=s.caps ? int(s.trimStart/kRoadPiece) : 0; k<pieces;) {
        const auto owned = [&](int i) {
            return s.whole || c.owns(s.at(std::min((i + 0.5) * kRoadPiece, s.len), 0.0));
        };
        if (!owned(k)) {
            if(c.clearance && s.bands.front()==Band::Road) {
                const double a=std::max(k*kRoadPiece,s.trimStart),b=std::min((k+1)*kRoadPiece,s.len-s.trimEnd);
                const auto d=glm::abs(s.at((a+b)*.5,0.)-c.origin-grid::kCellSize*.5);
                if(b>a && std::max(d.x,d.y)<grid::kCellSize*.5+(c.lod ? 22. : kJoinSamples)) {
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
        if (s.caps && (t0<=s.trimStart+1e-6 ? !s.joined[0] : c.lod==1)) walkEnd(c,s,t0,h0,-s.a);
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
            if (s.soil) t1=std::min(t1,t0+(c.lod ? 8. : 2.));
            t1 = s.taper.next(t0, t1, s.len);
            if (s.deck) t1 = deckCut(*s.deck, s.s, t0, t1);
            std::vector<double> h1 = section(t1);
            emitSection(c, s, t0, t1, h0, h1, lines);
            t0 = t1, h0 = std::move(h1);
        }
        if (s.caps && (t0>=s.len-s.trimEnd-1e-6 ? !s.joined[1] : c.lod==1)) walkEnd(c,s,t0,h0,s.a);
        k = end;
    }
}
void sidewalks(Ctx& c, const Near& near, const town::Road& r, std::size_t i, double arc, glm::dvec2 trim) {
    const glm::dvec2 p = r.pts[i], q = r.pts[i + 1];
    const double hw = r.width * 0.5, sw = r.sidewalk, len = glm::length(q - p);
    const double m0 = halfTurn(r, i), m1 = -halfTurn(r, i + 1);
    const bool in0 = i > 0, in1 = i + 2 < r.pts.size();                                     
    const glm::dvec2 a = (q - p) / len;
    for (const double s : {-1.0, 1.0}) {
        double last = trim.x;
        const auto fill = [&](double stop) {
            for (double t=last; t<stop-1e-5; t+=kRoadPiece)
                fillWalk(c,near,r,p+a*t,a,s,std::min(stop-t,kRoadPiece));
        };
        for (auto [t0, t1] : sidewalkRuns(near, r, i, s)) {
            t0 = std::max(t0, trim.x);
            t1 = std::min(t1, len - trim.y);
            if (t0 >= t1) continue;
            fill(t0);
            last = t1;
            // Adjacent cells can see different distant junctions. Keep
            // ownership and UVs on the street's original 8 m stations.
            const auto offs=s<0 ? std::vector<double>{-hw-sw,-hw} : std::vector<double>{hw,hw+sw};
            Strip w{p,a,len,offs,{Band::Walk},0.,true};
            w.s=arc; w.trimStart=t0; w.trimEnd=len-t1;
            w.bank[s < 0 ? 0 : 1] = true;                   
            w.kerbAt = s * hw, w.kerbSign = s;
            if (t0 == 0.0 && in0) w.mitre[0] = m0, w.joined[0] = true;
            if (t1 == len && in1) w.mitre[1] = m1, w.joined[1] = true;
            emitStrip(c, w);
        }
        fill(len - trim.y);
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
}
void addPolyline(Ctx& c, const Near& near, const town::Road& r, const std::vector<TerminalJunction>& terminals) {
    const double hw = r.width * 0.5;
    const double lift = liftOf(r.kind) + town::kLayerLift * r.layer;
    const double reach = c.lod ? r.halfCorridor() + 12.0 : kJoinSamples;
    const glm::dvec2 mn = c.origin - reach, mx = c.origin + grid::kCellSize + reach;
    std::vector<Line> lines;
    if (r.kind == RoadKind::Highway) {                                                      
        for (const double s : {-1.0, 1.0})
            for (const Line& l : {Line{1.5, &kYellow, 1.0, 1.0}, Line{5.0, &kWhite, 3.0, 12.0}, Line{8.5, &kWhite, 1.0, 1.0}})
                lines.push_back({s * l.offset, l.surface, l.dash, l.period});
    } else if (r.kind == RoadKind::Ring) lines = {{-0.2, &kYellow, 1.0, 1.0}, {0.2, &kYellow, 1.0, 1.0}};
    else if (r.width >= 11.0) lines = {{0.0, &kYellow, 3.0, 9.0}};
    if (r.hood < 0 && r.kind != RoadKind::Highway && r.width >= 6.) {
        lines.push_back({-hw + 0.4, &kWhite, 1.0, 1.0, &near, &r});
        lines.push_back({hw - 0.4, &kWhite, 1.0, 1.0, &near, &r});
    }
    c.hideLine = [&](glm::dvec2 p) { return near.blocked(p, &r, 0., 0., bool(r.grade)); };
    const std::uint64_t h = rng::hash(c.island.seed(), 0x41535048, std::llround(r.pts.front().x), std::llround(r.pts.front().y),
                                      std::llround(r.pts.back().x), std::llround(r.pts.back().y));
    const float age = float(h & 0xffff) / 65535.0f, warm = float((h >> 16) & 0xffff) / 65535.0f;
    c.asphalt = {Material::Asphalt, glm::vec3(0.88f + 0.26f * age) * glm::vec3(1.0f, 1.0f - 0.03f * warm, 1.0f - 0.07f * warm)};
    std::optional<dirt::Profile> soil;
    if (r.dirt) {
        if (c.lod<2 && r.width>2. && r.sidewalk<=0.) {
            soil.emplace(r,near.roads,c.origin,h);
            for (const auto& bridge:near.net->viaducts)
                if (&near.net->roads[bridge.road]==&r) soil->bridge(bridge.s0,bridge.s1);
        }
        const glm::vec3 soils[] = {{1.0f,.92f,.8f},{1.35f,1.47f,1.65f},{.62f,.55f,.52f},{1.24f,.89f,.7f}};
        c.asphalt = {Material::DirtTrack, soils[(h>>24)%4]};
        lines.clear();
    }
    const auto joins = junctionGrades(c, near, r);
    const double shift = double((h >> 32) % 4096);
    double at = 0.0;                         
    for (std::size_t i = 0; i < r.pts.size(); ++i) {
        const glm::dvec2 p = r.pts[i];
        const auto cuts = terminalTrim(terminals, r, p);
        const bool trimmed = cuts.x > 0. || cuts.y > 0.;
        if (!trimmed && c.owns(p)) {
            const auto* deck = near.deckOf(&r, at, at);
            if (!i || i + 1 == r.pts.size()) {
                const auto cap = deck ? EndCap::None : roadEnd(c, near, r, i);
                if (cap != EndCap::None) disc(c, p, hw, lift - .01, r, at, joins, cap == EndCap::Loose);
            } else if (!deck && r.sidewalk > 0. && !r.grade && c.lod < 2) {
                if (!highwayCovers(near, r, p)) disc(c, p, hw, lift - .01, r, at, joins);
            } else bendPavement(c, r, i, at, lift, joins, lines, deck);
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
        Strip road{p, (q - p) / len, len, pavementOffsets(c, r, p, q), {}, lift};
        if (!i) road.taper.start = widening(near, r, i);
        if (i + 2 == r.pts.size()) road.taper.end = widening(near, r, i + 1);
        road.uvAlong = segStart + shift, road.median = highway ? 1.5 : 0.0;
        road.bank = {r.sidewalk <= 0.0, r.sidewalk <= 0.0};                                 
        road.deck = near.deckOf(&r, segStart + 1e-6, at - 1e-6), road.s = segStart;
        if (soil && !road.deck && !highway) {
            road.soil=&*soil;
            road.offsets=soil->offsets();
        }
        road.bands.assign(road.offsets.size()-1,Band::Road);
        if (highway || road.deck) {
            road.sides = roadSides(r, i, len, &road.bank0, &road.bank1);
        } else {
            road.mitre = {halfTurn(r, i), -halfTurn(r, i + 1)};
            if (r.sidewalk <= 0.) road.inner = {halfTurn(r, i, true), -halfTurn(r, i + 1, true)};
        }
        road.trimStart = cuts.x;
        road.trimEnd = terminalTrim(terminals, r, q).y;
        if (r.grade) road.graded = &r;
        if (!joins.empty()) road.joins = &joins;
        emitStrip(c, road, lines);
        if (r.sidewalk > 0.0 && c.lod < 2) sidewalks(c, near, r, i, segStart, {road.trimStart, road.trimEnd});
    }
    if (near.hasBulb(&r) && c.owns(r.pts.back())) {
        const bool walk = r.sidewalk > 0.0 && c.lod < 2;
        disc(c, r.pts.back(), bulbRadius(r), lift - .005, r, at, joins, !walk);
        if (walk) bulbWalk(c, r), bulbJoins(c, near, r);
    }
    c.asphalt = kAsphalt;
}
}              
using namespace roadparts;
double roadHeight(const terrain::Island& island, glm::dvec2 p) { return town::roadHeight(island, p); }
double deckHeight(const terrain::Island& island, const town::Viaduct& v, double s, glm::dvec2 p) {
    return v.top(s, roadHeight(island, p)) + liftOf(RoadKind::Highway);
}
void addRoads(std::vector<Vertex>& out, const town::Plan& plan, grid::CellCoord cell, int lod, bool markings) {
    Ctx c{plan.island(), cell, grid::cellOrigin(cell), lod, MeshBuilder(out)};
    const CityGround city(plan, cell);
    const auto first=out.size();
    WalkClearance clearance;
    c.rail=&plan.railway(); c.city=&city; c.markings=markings;
    Near near;
    near.net = &plan.roads();
    const auto& roads = city.roads();
    for (const auto& ref : roads.roads) near.roads.push_back(ref.road);
    StreetSurface surface(plan.roads(), c.origin);
    if (std::any_of(near.roads.begin(), near.roads.end(), [](const auto* road) {
        return road->sidewalk>0. || (!road->grade && road->kind==RoadKind::Collector);
    })) {
        for (const auto* road : near.roads) surface.add(*road);
        c.surface = &surface;
    }
    // Even an unkerbed junction can have a wide bank reaching
    // across a neighbouring lane. Highways keep their banks at every LOD.
    if (lod < 2 || city.nearHighway()) c.clearance = &clearance;
    near.collectBulbs();
    JunctionLayout layout;
    layout.cornerFirst=first;
    if (!lod) c.crests=&layout.crests;
    if (lod < 2) addCorners(c, near);
    const auto terminals = terminalJunctions(c, near);
    for (const auto& [r,id]:roads.roads) {
        c.lod = r->highwayRoute() || town::mountainRoad(*r) ? 0 : lod;
        roadSpans(c,*near.net,id);
        const auto start=out.size(),strip=clearance.strips.size();
        addPolyline(c, near, *r, terminals);
        if (!lod) layout.ranges.push_back({r,start,out.size(),strip,clearance.strips.size()});
    }
    c.lod = lod; c.spans.clear();
    layout.build(c,near,terminals);
    for (const auto& junction : terminals) addTerminalPavement(c, near, junction);
    if(c.clearance) clearance.apply(out,first);
    passGuards(c,near);
    if (c.island.desert()) for (std::size_t i=first;i<out.size();++i) {
        auto& v=out[i];
        if (v.material==std::uint32_t(Material::Ground))
            v.color=c.island.desertTint(c.origin+glm::dvec2(v.pos.x,v.pos.z));
    }
}
}                  
