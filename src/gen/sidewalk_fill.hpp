#pragma once

#include "gen/road_parts.hpp"

namespace gen::roadparts {

using WalkPolygon = std::vector<glm::dvec2>;

// Partition the portion outside a convex clip into disjoint convex polygons.
inline void subtractWalk(std::vector<WalkPolygon>& faces, const WalkPolygon& clip) {
    std::vector<WalkPolygon> result;
    for (auto& face : faces) {
        const auto start = result.size();
        for (std::size_t k = 0; k < clip.size() && face.size() >= 3; ++k) {
            const auto a = clip[k], d = clip[(k+1)%clip.size()] - a;
            const auto side = [&](glm::dvec2 p) { return glm::dot(p-a, glm::dvec2(-d.y,d.x)); };
            WalkPolygon inside, outside;
            auto p = face.back();
            double s = side(p);
            for (const auto q : face) {
                const double t = side(q);
                if ((s < 0.) != (t < 0.)) {
                    const auto crossing = glm::mix(p,q,s/(s-t));
                    inside.push_back(crossing);
                    outside.push_back(crossing);
                }
                (t < 0. ? outside : inside).push_back(q);
                p = q;
                s = t;
            }
            if (inside.empty() && start == result.size()) {
                result.push_back(std::move(face));
                break;
            }
            if (outside.size() >= 3) result.push_back(std::move(outside));
            face = std::move(inside);
        }
    }
    faces.swap(result);
}

inline void trimWalk(std::vector<WalkPolygon>& faces, const Near& near, const town::Road& self,
                     glm::dvec2 centre, double extent, bool bank) {
    bool previous = true;
    for (const auto* road : near.roads) {
        if (road == &self) { previous = false; continue; }
        const double half = (bank || previous) ? road->halfCorridor() : road->width*.5;
        for (std::size_t k=1; k<road->pts.size(); ++k) {
            const auto a = road->pts[k-1], b = road->pts[k];
            if (a == b || town::segmentDistance(centre,a,b) > extent+half ||
                near.raisedAt(road,centre)) continue;
            const auto axis = glm::normalize(b-a);
            const auto normal = half*glm::dvec2(-axis.y,axis.x);
            subtractWalk(faces,{a-normal,b-normal,b+normal,a+normal});
            if (faces.empty()) return;
        }
    }
    for (const auto* bulb : near.bulbs) {
        const auto tip = bulb->pts.back();
        if (glm::distance(tip,centre) > extent + bulbRadius(*bulb)) continue;
        WalkPolygon circle;
        for (int i=0; i<16; ++i)
            circle.push_back(tip + bulbRadius(*bulb)*glm::dvec2(std::cos(i*kPi/8),std::sin(i*kPi/8)));
        subtractWalk(faces,circle);
    }
}

// Only real outer edges need a slope. Clip the apron independently of
// the footway so it reaches a skew street without poking through its kerb.
inline void walkApron(Ctx& c, const Near& near, const town::Road& self,
                      glm::dvec2 a, glm::dvec2 b, glm::dvec2 across, double ya, double yb) {
    const auto push=across*kBank, span=b-a;
    const auto centre=(a+b+push)*.5;
    std::vector<WalkPolygon> pieces{{a,b,b+push,a+push}};
    trimWalk(pieces,near,self,centre,.5*glm::length(span+push),true);
    if (pieces.empty()) return;
    if (pieces.size()==1 && pieces[0].size()==4 && pieces[0][0]==a && pieces[0][1]==b &&
        pieces[0][2]==b+push && pieces[0][3]==a+push) {
        bank(c,a,b,ya,yb,a+push,b+push);
        return;
    }
    const double sink=.08+c.lodLift();
    const double lowA=c.island.ground(a+push)-sink, lowB=c.island.ground(b+push)-sink;
    const auto pos=[&](glm::dvec2 q) {
        const double t=glm::dot(q-a,span)/glm::dot(span,span);
        const double d=glm::dot(q-a,across)/kBank;
        return c.local(q,glm::mix(glm::mix(ya,yb,t),glm::mix(lowA,lowB,t),d));
    };
    const auto uv=[&](glm::dvec2 q) { return glm::vec2(0,c.city ? c.city->paved(q) : 0.f); };
    c.m.surface=kBankSurface;
    for (const auto& face:pieces) for (std::size_t i=2;i<face.size();++i) {
        auto p=face[0], q=face[i-1], r=face[i];
        const float turn=glm::cross(pos(q)-pos(p),pos(r)-pos(p)).y;
        if (std::abs(turn)<1e-6f) continue;
        if (turn<0) std::swap(q,r);
        c.m.tri(pos(p),pos(q),pos(r),uv(p),uv(q),uv(r));
    }
}

// The straight runs stop early to leave space for rounded corners. Restore
// every unfilled part of that band, even when a third street splits it.
inline void fillWalk(Ctx& c, const Near& near, const town::Road& self, glm::dvec2 base,
                     glm::dvec2 along, double side, double length) {
    const glm::dvec2 across = side * glm::dvec2(-along.y,along.x);
    const auto kerb = base + across * (self.width*.5);
    const auto centre = kerb + along*(length*.5) + across*(self.sidewalk*.5);
    if (!c.owns(centre) || near.raisedAt(&self,centre)) return;
    const auto width = across*self.sidewalk;
    const auto end = kerb + along*length;
    std::vector<WalkPolygon> faces{{kerb,end,end+width,kerb+width}};
    const double extent = std::hypot(length,self.sidewalk)*.5;
    trimWalk(faces,near,self,centre,extent,false);
    if (faces.empty()) return;
    for (const auto& [a,b,d] : c.cornerCuts) {
        if (glm::any(glm::greaterThan(glm::min(a,glm::min(b,d)),centre+extent)) ||
            glm::any(glm::lessThan(glm::max(a,glm::max(b,d)),centre-extent))) continue;
        const double turn = (b.x-a.x)*(d.y-a.y)-(b.y-a.y)*(d.x-a.x);
        if (std::abs(turn)<1e-10) continue;
        subtractWalk(faces,turn>0 ? WalkPolygon{a,b,d} : WalkPolygon{a,d,b});
        if (faces.empty()) return;
    }
    const auto top = [&](glm::dvec2 p) { return c.local(p,c.street(p)+kKerbHeight-.004); };
    const auto uv = [&](glm::dvec2 p) {
        return glm::vec2(std::max(0.,glm::dot(p-kerb,across)),glm::dot(p-kerb,along));
    };
    for (const auto& face : faces) {
        double area=0;
        for (std::size_t i=2; i<face.size(); ++i) {
            const auto e=face[i-1]-face[0], f=face[i]-face[0];
            area+=std::abs(e.x*f.y-e.y*f.x);
        }
        if (area<1e-7) continue;
        c.m.surface = kWalk;
        for (std::size_t i=2; i<face.size(); ++i) {
            auto a=face[0], b=face[i-1], d=face[i];
            const auto n=glm::cross(top(b)-top(a),top(d)-top(a));
            if (std::abs(n.y)<1e-5f) continue;
            if (n.y<0) std::swap(b,d);
            c.m.tri(top(a),top(b),top(d),uv(a),uv(b),uv(d));
        }
        const auto outer=[&](glm::dvec2 p) { return std::abs(glm::dot(p-kerb-width,across))<1e-6; };
        for (std::size_t i=0; i<face.size(); ++i) {
            const auto p=face[i], q=face[(i+1)%face.size()];
            if (glm::distance(p,q)<.001) continue;
            const auto a=top(p), b=top(q);
            if (outer(p) && outer(q)) walkApron(c,near,self,p,q,across,a.y,b.y);
            const auto low=[&](glm::dvec2 x, float y) {
                return c.local(x,std::min(double(y-kSkirtDepth),c.island.ground(x)-.22));
            };
            c.m.surface=kKerb;
            c.quad(a,b,low(q,b.y),low(p,a.y),{0,0},{1,0},{1,1},{0,1},
                   float(side)*glm::cross(glm::vec3(0,1,0),b-a));
        }
    }
}

}
