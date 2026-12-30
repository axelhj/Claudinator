#pragma once

#include "gen/approach.hpp"
#include "gen/viaduct.hpp"
#include "gen/embankment.hpp"
#include "gen/road_parts.hpp"
#include "mesh_checks.hpp"
#include "shared_plan.hpp"
#include <doctest.h>

namespace bridge_checks {

struct Approach {
    glm::dvec2 centre,side;
    double height,edge;
};
inline Approach approach(const town::Plan& plan,const town::Viaduct& v,double s) {
    const auto& road=plan.roads().roads[v.road];
    double arc=0.;
    for (std::size_t k=1;k<road.pts.size();++k) {
        const auto d=road.pts[k]-road.pts[k-1];
        const double len=glm::length(d);
        if (len>1.e-6 && arc+len>s-1.e-6) {
            const auto p=road.pts[k-1]+d*((s-arc)/len);
            const auto side=gen::roadparts::roadSides(road,k-1,len).at(s-arc);
            const double pavement=road.grade ? road.gradeAt(s) : v.top(s,town::roadHeight(plan.island(),p));
            const double top=pavement+gen::roadparts::liftOf(road.kind)+town::kLayerLift*road.layer;
            return {p,glm::normalize(side),top,glm::length(side)*.5*road.width};
        }
        arc+=len;
    }
    FAIL("No station for abutment");
    return {};
}

inline float roadJoint(const town::Plan& plan,const Approach& q,int sign,int lod) {
    const auto forward=glm::dvec2(q.side.y,-q.side.x);
    struct Edge { glm::vec2 a,b; };
    std::vector<Edge> edges;
    float wall=0.f;
    int broad=0;
    const auto collect=[&](grid::CellCoord cell) {
        const auto origin=grid::cellOrigin(cell)-q.centre;
        const auto section=[&](const Vertex& v) {
            const auto p=origin+glm::dvec2(v.pos.x,v.pos.z);
            return glm::vec3(glm::dot(q.side,p),v.pos.y-q.height,glm::dot(forward,p));
        };
        std::vector<Vertex> mesh;
        gen::addViaducts(mesh,plan,cell,lod);
        mesh_checks::forEachTriangle(mesh,[&](const Vertex& a,const Vertex& b,const Vertex& c) {
            const auto m=Material(a.material);
            if (m!=Material::Rock && m!=Material::Ground && m!=Material::Concrete) return;
            const auto x=section(a),y=section(b),z=section(c);
            const auto in=[&](glm::vec3 p) {
                return std::abs(p.z)<.001f && p.y<-.4f && std::abs(p.x)>q.edge-.001 && std::abs(p.x)<q.edge+20.;
            };
            const auto edge=[&](glm::vec3 p,glm::vec3 r) {
                if (!in(p) || !in(r)) return;
                edges.push_back({glm::vec2(p),glm::vec2(r)});
                if (m==Material::Ground && std::abs(r.x-p.x)>3.f) ++broad;
            };
            edge(x,y);
            edge(y,z);
            edge(z,x);
            if (!in(x) || !in(y) || !in(z)) return;
            const auto area=mesh_checks::triCross(a,b,c)*.5f;
            const float facing=sign*float(glm::dot(forward,glm::dvec2(area.x,area.z)));
            CHECK(facing>0.f);
            wall+=facing;
        });
    };
    const auto lo=grid::cellAt(q.centre.x-9.,q.centre.y-9.);
    const auto hi=grid::cellAt(q.centre.x+9.,q.centre.y+9.);
    for (int z=lo.z;z<=hi.z;++z) for (int x=lo.x;x<=hi.x;++x) collect({x,z});
    CHECK(broad>=1);
    CHECK(wall>24.f);
    REQUIRE(!edges.empty());
    for (const auto& e:edges) {
        const auto count=std::count_if(edges.begin(),edges.end(),[&](const auto& f) {
            return glm::distance(e.a,f.b)<.001f && glm::distance(e.b,f.a)<.001f;
        });
        INFO("edge (" << e.a.x << ", " << e.a.y << ") to (" << e.b.x << ", " << e.b.y << ")");
        CHECK(count==1);
    }
    return wall;
}

}

TEST_CASE("approaches: the highway joins broad shoulders to the exact face of each open span") {
    const auto& plan=plan42();
    REQUIRE(!plan.roads().viaducts.empty());
    const auto& v=plan.roads().viaducts.front();
    for (int sign:{-1,1}) {
        CAPTURE(sign);
        const auto q=bridge_checks::approach(plan,v,sign==1 ? v.a0 : v.a1);
        const auto area=bridge_checks::roadJoint(plan,q,sign,0);
        for (int lod:{1,2}) {
            CAPTURE(lod);
            CHECK(bridge_checks::roadJoint(plan,q,sign,lod)==doctest::Approx(area).epsilon(.0001));
        }
    }
}

TEST_CASE("approaches: graded earth, crushed stone and vegetation clearance survive distance changes") {
    const auto& plan=plan42();
    REQUIRE(!plan.roads().viaducts.empty());
    const auto& v=plan.roads().viaducts.front();
    const auto q=bridge_checks::approach(plan,v,v.a0-12.);
    const auto cell=grid::cellAt(q.centre.x,q.centre.y);
    const auto origin=grid::cellOrigin(cell);
    const gen::Banks banks(plan,cell,plan.roadsNear(cell,88.));
    std::vector<glm::vec3> near;
    for (int lod:{0,1,2}) {
        CAPTURE(lod);
        std::vector<Vertex> mesh;
        gen::addViaducts(mesh,plan,cell,lod);
        float earth=0.f,stone=0.f;
        std::vector<glm::vec3> slopes;
        mesh_checks::forEachTriangle(mesh,[&](const Vertex& a,const Vertex& b,const Vertex& c) {
            const auto m=Material(a.material);
            if (m==Material::Rock && a.normal.y>.65f) {
                stone+=mesh_checks::triArea(a,b,c);
                const auto u=b.uv-a.uv,v=c.uv-a.uv;
                const float area=std::abs(u.x*v.y-u.y*v.x);
                CHECK(area==doctest::Approx(std::abs(mesh_checks::triCross(a,b,c).y)).epsilon(.002f));
            }
            if (m!=Material::Ground) return;
            earth+=mesh_checks::triArea(a,b,c);
            CHECK(a.normal.y>0.f);
            for (const auto* vertex:{&a,&b,&c}) {
                slopes.push_back(vertex->pos);
                const auto p=origin+glm::dvec2(vertex->pos.x,vertex->pos.z);
                CHECK(banks.covers(p,.65));
            }
        });
        CHECK(earth>30.f);
        CHECK(stone>6.f);
        if (lod==0) near=slopes;
        else {
            REQUIRE(slopes.size()==near.size());
            for (std::size_t k=0;k<slopes.size();++k)
                CHECK(glm::distance(near[k],slopes[k])<.0001f);
        }
    }
}

TEST_CASE("approaches: a neighbouring road and railway both block fill over their paths") {
    const auto& plan=plan42();
    REQUIRE(!plan.roads().viaducts.empty());
    const auto& v=plan.roads().viaducts.front();
    const auto q=bridge_checks::approach(plan,v,v.a0);
    const auto cell=grid::cellAt(q.centre.x,q.centre.y);
    gen::FillClearance space(plan,cell);
    const auto& road=plan.roads().roads[v.road];
    CHECK_FALSE(space.allows(q.centre,q.centre+q.side*5.,nullptr,nullptr));
    CHECK(space.allows(q.centre+q.side*q.edge,q.centre+q.side*(q.edge+7.),&road,nullptr));
    REQUIRE(!plan.localRail().lines.empty());
    const auto& r=plan.localRail().lines.front().route;
    const auto at=r.pts.front();
    gen::FillClearance crossing(plan,grid::cellAt(at.x,at.y));
    CHECK_FALSE(crossing.allows(at,at+r.normalAt(0)*4.,nullptr,nullptr));
}
