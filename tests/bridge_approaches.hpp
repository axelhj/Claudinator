#pragma once

#include "gen/railway.hpp"
#include "gen/abutment_detail.hpp"
#include "road_approaches.hpp"
#include "mesh_checks.hpp"
#include "shared_plan.hpp"
#include <doctest.h>

namespace bridge_checks {

inline grid::CellCoord railOwner(const town::Railway& r,std::size_t i) {
    return grid::cellAt(r.pts[i].x,r.pts[i].y);
}

// Count edges in the cross-section, with both pieces in world space.
// A missing wing, a seam at an LOD change or a backwards triangle leaves
// a directed edge without exactly one oppositely directed partner.
inline float localJoint(const town::Plan& plan,const town::Railway& r,std::size_t i,
                        int lod,int otherLod,bool collide) {
    const auto prev=(i+r.pts.size()-1)%r.pts.size();
    const auto n=r.normalAt(i),d=glm::dvec2(n.y,-n.x);
    const auto side=r.bridge[i] ? 1.f : -1.f;
    struct Edge { glm::vec2 a,b; };
    std::vector<Edge> edges;
    float wall=0.f,width=0.f;
    int shoulders=0,skirts=0,soffits=0;
    const auto collect=[&](grid::CellCoord cell,int level) {
        const auto origin=grid::cellOrigin(cell)-r.pts[i];
        const auto local=[&](const Vertex& v) {
            const auto p=origin+glm::dvec2(v.pos.x,v.pos.z);
            return glm::vec3(glm::dot(n,p),v.pos.y-r.height[i],glm::dot(d,p));
        };
        std::vector<Vertex> mesh;
        gen::addRailway(mesh,plan,cell,level,collide);
        mesh_checks::forEachTriangle(mesh,[&](const Vertex& a,const Vertex& b,const Vertex& c) {
            const auto m=Material(a.material);
            if (m!=Material::Rock && m!=Material::Ground && m!=Material::Concrete) return;
            const auto x=local(a),y=local(b),z=local(c);
            if (m==Material::Rock && (a.color==glm::vec3(.63f,.535f,.431f) ||
                                      a.color==glm::vec3(.49f,.445f,.383f))) {
                const auto u=b.uv-a.uv,v=c.uv-a.uv;
                const float area=std::abs(u.x*v.y-u.y*v.x);
                CHECK(area==doctest::Approx(std::abs(mesh_checks::triCross(a,b,c).y)).epsilon(.002f));
            }
            const auto in=[](glm::vec3 p) {
                return std::abs(p.z)<.001f && p.y<-.12f && std::abs(p.x)<15.31f;
            };
            const auto edge=[&](glm::vec3 p,glm::vec3 q) {
                if (!in(p) || !in(q)) return;
                edges.push_back({glm::vec2(p),glm::vec2(q)});
                width=std::max({width,std::abs(p.x),std::abs(q.x)});
                if (std::abs(std::abs(p.x)-2.94f)<.001f && std::abs(p.y+.316f)<.001f) ++shoulders;
                if (p.y<-2.f && q.y<-2.f && p.x*q.x<0.f) ++skirts;
                if (std::abs(p.y+1.23f)<.001f && std::abs(q.y+1.23f)<.001f && p.x*q.x<0.f) ++soffits;
            };
            edge(x,y);
            edge(y,z);
            edge(z,x);
            if (!in(x) || !in(y) || !in(z)) return;
            const auto area=mesh_checks::triCross(a,b,c)*.5f;
            const float facing=side*float(glm::dot(d,glm::dvec2(area.x,area.z)));
            CHECK(facing>0.f);
            wall+=facing;
        });
    };
    collect(railOwner(r,prev),lod);
    if (railOwner(r,prev)!=railOwner(r,i)) collect(railOwner(r,i),otherLod);
    CHECK(shoulders>=2);
    CHECK(soffits==2);
    CHECK(skirts==2);
    CHECK(wall>10.f);
    REQUIRE(!edges.empty());
    for (const auto& e:edges) {
        const auto count=std::count_if(edges.begin(),edges.end(),[&](const auto& f) {
            return glm::distance(e.a,f.b)<.001f && glm::distance(e.b,f.a)<.001f;
        });
        INFO("edge (" << e.a.x << ", " << e.a.y << ") to (" << e.b.x << ", " << e.b.y << ")");
        CHECK(count==1);
    }
    return width;
}

}

TEST_CASE("approaches: regional rail keeps full support at both ends, station ramps and cell seams") {
    const auto& plan=plan42();
    bool entry=false,exit=false,boundary=false,station=false,earth=false;
    for (const auto& line:plan.localRail().lines) {
        const auto& r=line.route;
        for (std::size_t i=0;i<r.pts.size();++i) {
            const auto prev=(i+r.pts.size()-1)%r.pts.size();
            if (bool(r.bridge[prev])==bool(r.bridge[i]) || line.crossing[prev] || line.crossing[i]) continue;
            if (r.height[i]-r.ground[i]<2.5 || plan.railway().distance(r.pts[i],36.)<36.) continue;
            const bool seam=bridge_checks::railOwner(r,i)!=bridge_checks::railOwner(r,prev);
            const bool near=std::any_of(r.stations.begin(),r.stations.end(),[&](const auto& s) {
                const double delta=std::abs(s.s-i*r.step);
                return std::min(delta,r.length()-delta)<100.;
            });
            bool& checked=r.bridge[i] ? entry : exit;
            if (checked && (!seam || boundary) && (!near || station) && earth) continue;
            CAPTURE(i);
            CAPTURE(near);
            CAPTURE(seam);
            float run=0.f;
            for (int lod:{0,1,2}) {
                CAPTURE(lod);
                const auto width=bridge_checks::localJoint(plan,r,i,lod,lod,false);
                if (lod) CHECK(width==doctest::Approx(run).epsilon(.0001));
                else run=width;
            }
            CHECK(bridge_checks::localJoint(plan,r,i,0,0,true)==doctest::Approx(run).epsilon(.0001));
            if (seam) for (const int lod:{0,2})
                CHECK(bridge_checks::localJoint(plan,r,i,lod,2-lod,false)==doctest::Approx(run).epsilon(.0001));
            checked=true;
            boundary|=seam;
            station|=near;
            earth|=run>5.5f;
            if (entry && exit && boundary && station && earth) return;
        }
    }
    CHECK(entry);
    CHECK(exit);
    CHECK(boundary);
    CHECK(station);
    CHECK(earth);
}

TEST_CASE("approaches: the regional platform entrance is closed underneath and remains walkable") {
    const auto& plan=plan42();
    const auto& service=plan.localRail();
    for (const auto& st:service.stations) {
        if (st.interchange) continue;
        const auto& r=service.lines[st.line].route;
        const auto i=std::size_t(std::lround(st.s/r.step));
        const auto cell=bridge_checks::railOwner(r,i);
        const auto along=r.dir(st.s);
        const auto p=r.at(st.s)+along*27.;
        const auto a=p+st.platform.right*5.94,b=p+st.platform.right*20.;
        const double start=town::kPlatformUp+r.height[i]-.004,end=plan.island().ground(b)-.12;
        if (start-end<2. || start-end>8.) continue;
        const auto mid=(a+b)*.5-grid::cellOrigin(cell);
        const auto top=float((start+end)*.5);
        for (int mode:{0,1,2,3}) {
            CAPTURE(mode);
            std::vector<Vertex> mesh;
            gen::addRailway(mesh,plan,cell,mode%3,mode==3);
            int caps=0,floor=0,underside=0;
            mesh_checks::forEachTriangle(mesh,[&](const Vertex& va,const Vertex& vb,const Vertex& vc) {
                if (Material(va.material)!=Material::Concrete) return;
                const auto matches=[&](const Vertex& v) {
                    const auto rel=glm::dvec2(v.pos.x,v.pos.z)-mid;
                    const double x=glm::dot(rel,st.platform.right),z=glm::dot(rel,along);
                    if (std::abs(std::abs(x)-7.03)>.002 || std::abs(std::abs(z)-1.5)>.002) return false;
                    const double level=top+(end-start)*x/14.06;
                    return std::abs(v.pos.y-level)<.002 || std::abs(v.pos.y-level+.28)<.002;
                };
                if (!matches(va) || !matches(vb) || !matches(vc)) return;
                const auto n=va.normal;
                if (std::abs(glm::dot(st.platform.right,glm::dvec2(n.x,n.z)))>.99) ++caps;
                if (n.y>.8f) ++floor;
                if (n.y<-.8f) ++underside;
            });
            CHECK(caps==4);
            CHECK(floor==2);
            CHECK(underside==2);
        }
        return;
    }
    FAIL("No elevated station in fixture");
}

TEST_CASE("approaches: loose ballast sits on the twisted bank and stays within the near mesh budget") {
    const glm::vec3 a(0,5,0),b(18,6,-18),c(20,4.7f,-16),d(1,3.8f,1);
    std::vector<Vertex> mesh;
    MeshBuilder m(mesh);
    Rng variation(462);
    gen::ballastStones(m,variation,a,b,c,d,true);
    CHECK(mesh.size()==96);
    gen::ballastStones(m,variation,a,b,c,d,false);
    CHECK(mesh.size()==156);
    mesh_checks::checkValid(mesh);
    for (const auto& v:mesh) {
        CHECK(v.material==unsigned(Material::Rock));
        const float u=(v.pos.x-v.pos.z)/36.f;
        REQUIRE(u>0.f);
        REQUIRE(u<1.f);
        const float across=(v.pos.x+v.pos.z)*.5f;
        const float t=across>u*2.f ? across-u : across*.5f;
        const float height=u>t ? a.y*(1-u)+b.y*(u-t)+c.y*t : a.y*(1-t)+c.y*u+d.y*(t-u);
        CHECK(std::abs(v.pos.y-height)<.28f);
    }
    const auto count=mesh.size();
    gen::ballastStones(m,variation,a,b,b,d,true);
    CHECK(mesh.size()==count);
}
