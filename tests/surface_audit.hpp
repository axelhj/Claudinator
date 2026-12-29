#pragma once

#include "scene.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <span>
#include <vector>

// Test-only surface inspection in mesh-local metres. Triangle numbers
// index the submitted draw list, even after the broad phase sorts it.
namespace surface_audit {

using Point=glm::dvec3;

struct Triangle {
    std::array<Point,3> p;
    Point lo,hi,normal;
    std::size_t index;
    unsigned material;
};

struct Overlap {
    std::size_t first,second,view;
    Point centre;
    double area,gap;
};

struct Options {
    // 1.5 mm over 40 mm² or more, normals within about one degree.
    double gap=.0015, area=.00004, alignment=.9998;
};

// Intersect B's projection with A, carrying B's original heights through
// all three half-plane clips. The polygon has at most six corners.
inline bool clip(const Triangle& a,const Triangle& b,const Options& options,Overlap& hit) {
    std::array<Point,8> p{},q{};
    std::copy(b.p.begin(),b.p.end(),p.begin());
    int n=3;
    for (int k=0;k<3;++k) {
        const auto start=a.p[k],edge=a.p[(k+1)%3]-start;
        const auto inward=glm::cross(a.normal,edge);
        int m=0;
        auto prev=p[n-1];
        double d=glm::dot(prev-start,inward);
        for (int i=0;i<n;++i) {
            const double e=glm::dot(p[i]-start,inward);
            if ((d<0. && e>0.) || (d>0. && e<0.))
                q[m++]=glm::mix(prev,p[i],d/(d-e));
            if (e>=0.) q[m++]=p[i];
            prev=p[i];
            d=e;
        }
        if (m<3) return false;
        n=m;
        std::swap(p,q);
    }
    Point centre(0.);
    double gap=0.,area=0.;
    for (int i=0;i<n;++i) {
        const double depth=glm::dot(p[i]-a.p[0],a.normal);
        gap=std::max(gap,std::abs(depth));
        if (gap>options.gap) return false;
        centre+=p[i]-.5*depth*a.normal;
        if (i>=2) area+=.5*glm::dot(a.normal,glm::cross(p[i-1]-p[0],p[i]-p[0]));
    }
    if (area<options.area) return false;
    hit={a.index,b.index,0,centre/double(n),area,gap};
    return true;
}

inline std::vector<Triangle> prepare(std::span<const Vertex> mesh) {
    std::vector<Triangle> sorted;
    sorted.reserve(mesh.size()/3);
    for (std::size_t i=0;i+2<mesh.size();i+=3) {
        const Point a(mesh[i].pos),b(mesh[i+1].pos),c(mesh[i+2].pos);
        const auto n=glm::cross(b-a,c-a);
        if (glm::dot(n,n)<1.e-20) continue;
        sorted.push_back({{a,b,c},glm::min(a,glm::min(b,c)),glm::max(a,glm::max(b,c)),
                          glm::normalize(n),i/3,mesh[i].material});
    }
    std::sort(sorted.begin(),sorted.end(),[](auto& a,auto& b){return a.lo.z<b.lo.z;});
    return sorted;
}

// Respect back-face culling and look through transparent cabin glass.
inline bool clear(const std::vector<Triangle>& all,Point eye,Point target,
                  std::size_t skipA=SIZE_MAX,std::size_t skipB=SIZE_MAX) {
    const auto ray=target-eye;
    const auto lo=glm::min(eye,target),hi=glm::max(eye,target);
    for (const auto& t:all) {
        if (t.lo.z>hi.z) break;
        if (t.index==skipA || t.index==skipB || t.material==unsigned(Material::CarGlass)) continue;
        if (glm::any(glm::greaterThan(t.lo,hi)) || glm::any(glm::lessThan(t.hi,lo))) continue;
        const auto e=t.p[1]-t.p[0],f=t.p[2]-t.p[0],p=glm::cross(ray,f);
        const double det=glm::dot(e,p);
        if (det<=1.e-13) continue;
        const auto d=eye-t.p[0];
        const double u=glm::dot(d,p);
        if (u<0. || u>det) continue;
        const auto cross=glm::cross(d,e);
        const double v=glm::dot(ray,cross);
        if (v<0. || u+v>det) continue;
        const double depth=glm::dot(f,cross)/det;
        if (depth>0. && depth<1.-1.e-7) return false;
    }
    return true;
}

// Occluded faces inside closed trim boxes do not compete for a pixel.
inline bool visible(Point eye,const Triangle& a,const Triangle& b,const Overlap& hit,
                    const std::vector<Triangle>& all) {
    const auto ray=hit.centre-eye;
    const double da=glm::dot(ray,a.normal),db=glm::dot(ray,b.normal);
    if (da>=0. || db>=0.) return false;
    const double limit=std::min(glm::dot(a.p[0]-eye,a.normal)/da,glm::dot(b.p[0]-eye,b.normal)/db);
    if (limit<=0.) return false;
    return clear(all,eye,eye+ray*limit,a.index,b.index);
}

inline std::vector<Overlap> inspect(std::span<const Vertex> mesh,std::span<const Point> eyes={},
                                    Options options={}) {
    // Sweep along the long axis of the vehicle. Only locally overlapping
    // bounds and same-facing, almost parallel triangles need clipping.
    const auto sorted=prepare(mesh);
    std::vector<Overlap> out;
    for (std::size_t i=0;i<sorted.size();++i) {
        const auto& a=sorted[i];
        for (std::size_t j=i+1;j<sorted.size();++j) {
            const auto& b=sorted[j];
            if (b.lo.z>a.hi.z+options.gap) break;
            if (a.hi.x+options.gap<b.lo.x || b.hi.x+options.gap<a.lo.x ||
                a.hi.y+options.gap<b.lo.y || b.hi.y+options.gap<a.lo.y ||
                glm::dot(a.normal,b.normal)<options.alignment) continue;
            Overlap hit;
            if (!clip(a,b,options,hit)) continue;
            if (!eyes.empty()) {
                while (hit.view<eyes.size() && !visible(eyes[hit.view],a,b,hit,sorted)) ++hit.view;
                if (hit.view==eyes.size()) continue;
            }
            out.push_back(hit);
        }
    }
    std::sort(out.begin(),out.end(),[](auto& a,auto& b){return a.area>b.area;});
    return out;
}

} // namespace surface_audit
