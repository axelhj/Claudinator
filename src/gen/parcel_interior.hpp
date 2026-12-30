#pragma once

#include "gen/interior.hpp"
#include "gen/interior_wreck.hpp"
#include "gen/parcel_geometry.hpp"

namespace gen::parcel {

// Divide around stairs, atria or a blast hole before clipping each solid
// strip to the actual edge beams. All clips stay in building-local metres.
inline std::vector<Footprint> floorSections(Footprint bounds,const std::vector<Footprint>& holes) {
    std::vector<Footprint> pieces{bounds};
    for (const auto& hole:holes) {
        std::vector<Footprint> next;
        for (const auto& a:pieces) {
            const auto lo=glm::max(a.min,hole.min),hi=glm::min(a.max,hole.max);
            if (glm::any(glm::greaterThanEqual(lo,hi))) {
                next.push_back(a);
                continue;
            }
            next.push_back({a.min,{lo.x,a.max.y}});
            next.push_back({{hi.x,a.min.y},a.max});
            next.push_back({{lo.x,a.min.y},{hi.x,lo.y}});
            next.push_back({{lo.x,hi.y},{hi.x,a.max.y}});
        }
        pieces=std::move(next);
    }
    return pieces;
}

// Intersect a convex perimeter of at most five points with a rectangle.
// Each half-plane can add at most one vertex.
struct Cut {
    std::array<glm::vec2,9> v{};
    int count=0;

    void push(glm::vec2 p) {
        if (count && glm::distance(v[std::size_t(count-1)],p)<.00025f) return;
        v[std::size_t(count++)]=p;
    }

    void trim(int axis,float line,float sign) {
        if (count<3) return;
        Cut next;
        auto prev=v[std::size_t(count-1)];
        float a=(prev[axis]-line)*sign;
        for (int i=0;i<count;++i) {
            const auto q=v[std::size_t(i)];
            const float b=(q[axis]-line)*sign;
            if ((a<0)!=(b<0)) {
                auto p=glm::mix(prev,q,a/(a-b));
                p[axis]=line;
                next.push(p);
            }
            if (b>=0) next.push(q);
            prev=q;
            a=b;
        }
        if (next.count>1 && glm::distance(next.v[0],next.v[std::size_t(next.count-1)])<.00025f) --next.count;
        *this=next;
    }
};

inline Cut clip(const Ring& outline,Footprint box) {
    Cut result;
    if (box.size().x<.01f || box.size().y<.01f) return result;
    for (auto v:outline) result.push(v);
    result.trim(0,box.min.x,1);
    result.trim(0,box.max.x,-1);
    result.trim(1,box.min.y,1);
    result.trim(1,box.max.y,-1);
    return result;
}

inline glm::vec3 localToCell(const InteriorPlan& plan,glm::dvec2 origin,glm::vec3 p) {
    const auto world=plan.world(p);
    return {float(world.x-origin.x),float(world.y),float(world.z-origin.y)};
}

inline void slab(MeshBuilder& m,const InteriorPlan& p,const std::vector<Footprint>& pieces,
                 float bottom,float top,CellColliders& collision,glm::dvec2 origin) {
    const auto& box=p.floors.front().bounds;
    const auto outline=inset(p.outline.ring(box.min,box.max),.05f);
    const auto first=m.size();
    for (const auto& area:pieces) {
        const auto cut=clip(outline,area);
        prism(m,cut.v,cut.count,bottom,top==0.f ? blast::capLift : top);
    }
    // The Jolt static mesh uses exactly the rendered slab triangulation,
    // leaving the narrow end of a triangular building and its stairs open.
    for (auto i=first;i<m.size();++i) {
        auto q=m.vertices()[i].pos;
        if (top==0.f && q.y>0.f) q.y=0.f;
        collision.triangles.push_back(localToCell(p,origin,q));
    }
}

struct Lining {
    MeshBuilder& m;
    const InteriorPlan& plan;
    CellColliders& collision;
    glm::dvec2 origin;

    // Tangential run per metre of reveal at the corner. A square joint
    // uses 1.0, while the point of a wedge needs a much longer mitre.
    glm::vec2 runs(const Frame& f) const {
        const auto b=plan.floors.front().bounds;
        const auto r=plan.outline.ring(b.min,b.max);
        const glm::vec2 p(f.origin.x,f.origin.z),n(f.out.x,f.out.z);
        const auto run=[&](glm::vec2 edge) {
            const float dot=glm::dot(n,normal(edge));
            return std::sqrt(std::max(0.f,1.f-dot)/std::max(.01f,1.f+dot));
        };
        for (int i=0;i<r.count;++i) if (r[i]==p)
            return {run(p-r[i ? i-1 : r.count-1]),run(r[(i+2)%r.count]-r.next(i))};
        return {0.f,0.f};
    }

    // Project the same longitudinal interval into the wall basis for
    // both pane reveals and their colliders. Diagonal façades must never
    // become room-sized axis-aligned boxes.
    void wall(const Wall& side,float a,float b,float low,float high,float z0,float z1,
              Surface surface,bool solid,bool draw) const {
        const auto& f=side.frame;
        if (b-a<=.01f || high-low<=.01f || z1-z0<=.01f) return;
        if (!plan.outline.angular()) {
            const auto v=f.at(a,low-f.origin.y,z1),w=f.at(b,high-f.origin.y,z0);
            const auto half=glm::abs(w-v)*.5f,c=(v+w)*.5f;
            if (draw) {
                m.surface=surface;
                m.box(c,half);
            }
            if (solid) collision.boxes.push_back({localToCell(plan,origin,c),half,plan.front});
            return;
        }
        const auto tangent=a<1.42f || b>side.width-1.42f ? runs(f) : glm::vec2(0);
        const auto ends=[&](float d) {
            return glm::vec2(std::max(a,-d*tangent.x),std::min(b,side.width+d*tangent.y));
        };
        if (draw) {
            m.surface=surface;
            const auto back=ends(z0),front=ends(z1);
            if (back.y-back.x<=.002f || front.y-front.x<=.002f) return;
            if (back==front) m.block(f,{{a,low-f.origin.y},{b,high-f.origin.y}},z0,z1,kAllFaces);
            else {
                const auto point=[&](float x,float z) {
                    const auto v=f.at(x,0,z);
                    return glm::vec2(v.x,v.z);
                };
                const std::array<glm::vec2,4> section{{point(front.x,z1),point(front.y,z1),
                                                      point(back.y,z0),point(back.x,z0)}};
                prism(m,section,4,low,high);
            }
        }
        if (!solid) return;
        const auto interval=ends((z0+z1)*.5f);
        a=interval.x;
        b=interval.y;
        if (b-a<=.01f) return;
        const auto c=f.at((a+b)*.5f,(low+high)*.5f-f.origin.y,(z0+z1)*.5f);
        const auto right=glm::vec2(plan.front.y,-plan.front.x);
        const auto normal=right*f.out.x+plan.front*f.out.z;
        collision.boxes.push_back({localToCell(plan,origin,c),{(b-a)*.5f,(high-low)*.5f,(z1-z0)*.5f},normal});
    }

    void parapet(Footprint box,float low,float high,Surface guard) const {
        for (const auto& side:walls(box,plan.outline,low))
            wall(side,.05f,side.width-.05f,low,high,-.30f,-.05f,guard,true,false);
    }
};

} // namespace gen::parcel
