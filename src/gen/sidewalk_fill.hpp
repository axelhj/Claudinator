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
    bool previous = true;
    for (const auto* road : near.roads) {
        if (road == &self) { previous = false; continue; }
        const double half = previous ? road->halfCorridor() : road->width*.5;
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
    const auto& mesh = c.m.vertices();
    for (std::size_t i=c.cornerStart; i<c.cornerEnd && !faces.empty(); i+=3) {
        const auto& v = mesh[i];
        if (v.normal.y < .5f || (v.material != unsigned(Material::Paving) &&
                                  v.material != unsigned(Material::Asphalt))) continue;
        const auto point = [&](int j) { return c.origin+glm::dvec2(mesh[i+j].pos.x,mesh[i+j].pos.z); };
        const auto a=point(0), b=point(1), d=point(2);
        if (glm::any(glm::greaterThan(glm::min(a,glm::min(b,d)),centre+extent)) ||
            glm::any(glm::lessThan(glm::max(a,glm::max(b,d)),centre-extent))) continue;
        subtractWalk(faces,{a,d,b});
    }
    const auto top = [&](glm::dvec2 p) { return c.local(p,c.street(p)+kKerbHeight-.004); };
    const auto uv = [&](glm::dvec2 p) {
        return glm::vec2(std::max(0.,glm::dot(p-kerb,across)),glm::dot(p-kerb,along));
    };
    for (const auto& face : faces) {
        c.m.surface = kWalk;
        for (std::size_t i=2; i<face.size(); ++i) {
            auto a=face[0], b=face[i-1], d=face[i];
            const auto n=glm::cross(top(b)-top(a),top(d)-top(a));
            if (std::abs(n.y)<1e-5f) continue;
            if (n.y<0) std::swap(b,d);
            c.m.tri(top(a),top(b),top(d),uv(a),uv(b),uv(d));
        }
        c.m.surface = kKerb;
        for (std::size_t i=0; i<face.size(); ++i) {
            const auto a=top(face[i]), b=top(face[(i+1)%face.size()]);
            const auto down=glm::vec3(0,kSkirtDepth,0);
            if (glm::distance(a,b)<.001f) continue;
            c.quad(a,b,b-down,a-down,{0,0},{1,0},{1,1},{0,1},
                   float(side)*glm::cross(glm::vec3(0,1,0),b-a));
        }
    }
}

}
