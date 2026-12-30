#pragma once

#include "mountain_grade.hpp"
#include "mountain_handoffs.hpp"
#include "mountain_shelves.hpp"
#include "ridge_profile.hpp"
#include "gen/viaduct.hpp"
#include "gen/pass_guard.hpp"
#include "mesh_checks.hpp"
#include "shared_plan.hpp"

#include <doctest.h>
#include <algorithm>
#include <cmath>
#include <set>

TEST_CASE("mountain roads: passes are distributed, with visible junctions and room for both banks") {
    const auto& plan=plan42();
    const auto& net=plan.roads();
    std::set<std::pair<int,int>> districts;
    int count=0, urban=0, high=0, remote=0;
    double distance=0., tightest=2., worst=1.;
    for (std::size_t id=0;id<net.roads.size();++id) {
        const auto& road=net.roads[id];
        if (!town::mountainRoad(road)) continue;
        CAPTURE(id);
        const auto& p=road.pts;
        REQUIRE(p.size()>3);
        const auto mid=p[p.size()/2];
        districts.emplace(int(std::floor(mid.x/50000.)),int(std::floor(mid.y/50000.)));
        ++count;
        remote+=glm::length(mid)>650000.;
        urban+=std::any_of(plan.towns().begin(),plan.towns().end(),[&](const auto& t) {
            return t.city && glm::distance(mid,t.centre)<32000.;
        });
        double arc=0., peak=0.;
        for (std::size_t j=1;j<p.size();++j) {
            const auto v=p[j]-p[j-1], q=(p[j]+p[j-1])*.5;
            const double len=glm::length(v);
            REQUIRE(len>1.);
            if (j>1) worst=std::min(worst,glm::dot(v/len,glm::normalize(p[j-1]-p[j-2])));
            peak=std::max(peak,road.gradeAt(arc+len*.5));
            CHECK_FALSE(plan.onAirfield(q,140.));
            CHECK_FALSE(plan.onHarbour(q,120.));
            CHECK(plan.trackDistance(q,17.)>=17.);
            // Express rail exists at survey time. A local line added
            // afterwards can cross the pass if it has a viaduct.
            constexpr double margin=town::kRailHalf+60.;
            CHECK(plan.railway().distance(q,margin)>=margin);
            const auto cell=grid::cellAt(q.x,q.y);
            for (auto line:plan.localRail().in(cell)) {
                const auto& rail=plan.localRail().lines[line].route;
                for (auto k:rail.segmentsIn(cell)) {
                    const auto hit=town::segmentCross(p[j-1],p[j],rail.pts[k],rail.pts[rail.next(k)]);
                    if (!hit) continue;
                    CHECK(rail.bridge[k]!=0);
                    CHECK(rail.heightAt((k+hit->y)*rail.step)>road.gradeAt(arc+len*hit->x)+8.);
                }
            }
            arc+=len;
        }
        high+=peak>300.;
        distance+=arc;
        for (bool end:{false,true}) {
            const auto at=end ? p.back() : p.front();
            const auto direction=glm::normalize((end ? p[p.size()-2] : p[1])-at);
            bool joined=false;
            for (std::size_t i=0;i<id;++i) {
                if (!net.near(i,at,.1) || !plan.roadHasAccess(i)) continue;
                const auto& parent=net.roads[i];
                if (parent.kind!=town::RoadKind::Arterial || parent.pts.size()<3) continue;
                const auto node=std::find(parent.pts.begin()+1,parent.pts.end()-1,at);
                if (node==parent.pts.end()-1) continue;
                const double s=town::arcLength(parent,at);
                for (const auto& deck:net.viaducts)
                    if (deck.road==i) CHECK((s<deck.s0-55. || s>deck.s1+55.));
                for (auto v:{node[-1],node[1]}) {
                    const double cosine=std::abs(glm::dot(glm::normalize(v-at),direction));
                    tightest=std::min(tightest,std::acos(glm::clamp(cosine,0.,1.)));
                }
                joined=true;
            }
            CHECK(joined);
        }
    }
    MESSAGE(count," passes, ",distance*.001," km, ",districts.size()," districts, ",urban,
            " near cities, ",high," above 300 m, ",remote," remote");
    CHECK(count>=45);
    CHECK(distance>80000.);
    CHECK(districts.size()>=26);
    CHECK(urban>=6);
    CHECK(high>=6);
    CHECK(remote>=8);
    CHECK(tightest>.47);
    CHECK(worst>.90);
}

TEST_CASE("mountain roads: engineered passes scale high ridges on graded cuttings and supported spans") {
    const auto& plan=plan42();
    const auto& net=plan.roads();
    const auto& land=plan.island();
    int passes=0,spans=0,piers=0;
    double longest=0.,summit=0.,gain=0.,cut=0.,height=0.;
    std::optional<grid::CellCoord> cell;
    glm::dvec2 footing{};
    for (std::size_t i=0;i<net.roads.size();++i) {
        const auto& r=net.roads[i];
        if (!town::engineeredPass(r)) continue;
        ++passes;
        CAPTURE(i);
        REQUIRE(town::mountainRoad(r));
        REQUIRE(plan.roadHasAccess(i));
        REQUIRE(r.pts.size()>100);
        double arc=0.,peak=0.;
        for (std::size_t j=1;j<r.pts.size();++j) {
            const auto p=r.pts[j];
            arc+=glm::distance(p,r.pts[j-1]);
            const auto y=r.gradeAt(arc);
            peak=std::max(peak,y);
            cut=std::max(cut,land.groundBeforeRoadCuts(p)-y);
        }
        summit=std::max(summit,peak);
        longest=std::max(longest,arc);
        gain=std::max(gain,peak-std::max(r.gradeAt(0.),r.gradeAt(arc)));
        for (const auto& deck:net.viaducts) {
            if (deck.road!=i) continue;
            ++spans;
            REQUIRE(deck.piers.size()>=2);
            CHECK(deck.piers.front()-deck.s0<=3.01);
            CHECK(deck.s1-deck.piers.back()<=3.01);
            REQUIRE(deck.s0<deck.a0);
            REQUIRE(deck.a0<deck.a1);
            REQUIRE(deck.a1<deck.s1);
            double previous=deck.a0;
            auto next=std::size_t(1);
            double before=0.;
            for (double s:deck.piers) {
                ++piers;
                CHECK(s>previous);
                CHECK(s-previous<=town::kPierSpacing+.01);
                previous=s;
                while (next+1<r.pts.size()) {
                    const double step=glm::distance(r.pts[next-1],r.pts[next]);
                    if (before+step>=s) break;
                    before+=step;
                    ++next;
                }
                const auto a=r.pts[next-1],b=r.pts[next];
                const auto p=glm::mix(a,b,(s-before)/glm::distance(a,b));
                CHECK(town::spanInCell(r,deck,grid::cellAt(p.x,p.y)));
                const double space=r.gradeAt(s)-land.ground(p);
                CHECK(space>town::kDeckDepth+1.);
                if (space>height) height=space,cell=grid::cellAt(p.x,p.y),footing=p;
            }
            CHECK(deck.a1-previous<=town::kPierSpacing+.01);
        }
    }
    MESSAGE(passes," engineered passes, summit ",summit,", ascent ",gain,", longest ",longest,
            ", greatest excavation ",cut,", spans ",spans,", piers ",piers,", highest support ",height);
    REQUIRE(passes>0);
    CHECK(summit>700.);
    CHECK(gain>500.);
    CHECK(longest>12000.);
    CHECK(cut>5.);
    CHECK(height>11.);
    REQUIRE(cell);
    std::vector<Vertex> collision;
    gen::addViaductColliders(collision,plan,*cell);
    mesh_checks::checkValid(collision,.3f);
    const auto bearings=[](const std::vector<Vertex>& vertices) {
        std::vector<glm::vec3> pads;
        for (const auto& v:vertices)
            if (v.material==std::uint32_t(Material::Rubber)) pads.push_back(v.pos);
        return pads;
    };
    const auto bounds=[](const std::vector<Vertex>& vertices) {
        glm::vec3 lo(1.e7f),hi(-1.e7f);
        for (const auto& v:vertices) lo=glm::min(lo,v.pos),hi=glm::max(hi,v.pos);
        return std::pair{lo,hi};
    };
    const auto rubber=bearings(collision);
    REQUIRE_FALSE(rubber.empty());
    const auto reflectors=[](const std::vector<Vertex>& vertices) {
        return std::count_if(vertices.begin(),vertices.end(),[](const auto& v) {
            return v.material==std::uint32_t(Material::Aluminum) && v.color.x>.96f && v.color.z<.12f;
        });
    };
    CHECK(reflectors(collision)==0);
    for (int lod:{0,1,2}) {
        std::vector<Vertex> mesh;
        gen::addViaducts(mesh,plan,*cell,lod);
        REQUIRE_FALSE(mesh.empty());
        mesh_checks::checkValid(mesh,.3f);
        // The panel recesses, bearing shoes and reflectors are only
        // visible details. The envelope and rubber contact faces stay put.
        if (lod<2) CHECK(bool(bearings(mesh)==rubber));
        if (!lod) {
            const auto [low,high]=bounds(mesh);
            const auto [a,b]=bounds(collision);
            CHECK(glm::distance(low,a)<.01f);
            CHECK(glm::distance(high,b)<.01f);
            CHECK(reflectors(mesh)>0);
        } else CHECK(reflectors(mesh)==0);
        if (lod==2) CHECK(bearings(mesh).empty());
        // Every lower plinth corner must enter the visible ground as
        // well as the continuous heightfield, even on a steep face.
        gen::TerrainProbe terrain(land);
        double lowest=1.e7;
        for (const auto& v:mesh) {
            const auto p=grid::cellOrigin(*cell)+glm::dvec2(v.pos.x,v.pos.z);
            if (glm::distance(p,footing)<8.) lowest=std::min(lowest,double(v.pos.y));
        }
        std::set<std::pair<int,int>> corners;
        for (const auto& v:mesh) {
            const auto p=grid::cellOrigin(*cell)+glm::dvec2(v.pos.x,v.pos.z);
            if (glm::distance(p,footing)>=8. || std::abs(v.pos.y-lowest)>.01) continue;
            CHECK(land.ground(p)>lowest);
            CHECK(terrain.height(p)>lowest);
            corners.emplace(int(v.pos.x*100.),int(v.pos.z*100.));
        }
        CHECK(corners.size()>=(lod==2 ? 4u : 8u));
    }
}

TEST_CASE("mountain roads: the outside guard follows the steep bank and opens for a side road") {
    terrain::Island land(32);
    land.setGroundProfile([](std::uint64_t,glm::dvec2 p){return p.y>133. ? 90. : 120.;});
    town::RoadNet net;
    net.roads.resize(2);
    auto& pass=net.roads[0];
    pass.kind=town::RoadKind::Collector;
    pass.width=8.;
    for (int i=0;i<=20;++i) pass.pts.emplace_back(i*12.,128.);
    town::surveyedPass(pass,{120.,120.},{std::vector<float>(61,120.f),{}});
    auto& branch=net.roads[1];
    branch.width=7.;
    branch.pts={{120.,128.},{120.,212.}};
    gen::roadparts::Near near;
    near.net=&net;
    near.roads={&pass,&branch};
    for (bool visible:{true,false}) for (int lod:{0,1,2}) {
        std::vector<Vertex> mesh;
        gen::roadparts::Ctx ctx{land,{0,0},{0.,0.},lod,MeshBuilder(mesh)};
        ctx.markings=visible;
        gen::roadparts::passGuards(ctx,near);
        mesh_checks::checkValid(mesh,.65f);
        bool misplaced=false;
        float top=0.f;
        for (const auto& v:mesh) {
            misplaced|=std::abs(v.pos.x-120.f)<3.9f || v.pos.z<131.9f || v.pos.z>132.4f;
            top=std::max(top,v.pos.y);
        }
        CHECK_FALSE(misplaced);
        CHECK(top>120.8f);
        CHECK((top>121.1f)==(visible && !lod));
    }
    // Turn away from the exposed slope. Only the visible outer
    // railing should carry an arrow, with clear road underneath.
    near.roads={&pass};
    for (std::size_t k=11;k<pass.pts.size();++k) pass.pts[k].y-=6.*double(k-10);
    for (bool visible:{true,false}) {
        std::vector<Vertex> mesh;
        gen::roadparts::Ctx ctx{land,{0,0},{0.,0.},0,MeshBuilder(mesh)};
        ctx.markings=visible;
        gen::roadparts::passGuards(ctx,near);
        mesh_checks::checkValid(mesh,.65f);
        CHECK(std::any_of(mesh.begin(),mesh.end(),[](const auto& v){ return v.pos.y>122.f; })==visible);
    }
}

TEST_CASE("mountain roads: a short ravine and a shelf over a cliff both carry a supported deck") {
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t,glm::dvec2 p) {
        if (p.x>72. && p.x<96.) return 38.;
        if (p.x>116. && p.x<180. && p.y<3.) return 86.;
        return 121.;
    });
    town::mountain::ridge::Grade survey;
    std::vector<glm::dvec2> line;
    for (int k=0;k<=64;++k) {
        if (k) survey.arc.push_back(k*4.);
        line.emplace_back(k*4.,0.);
        survey.profile.grade.push_back(120.f);
    }
    const auto spans=town::mountain::ridge::supports(land,line,survey,0);
    REQUIRE(spans.size()==2);
    CHECK(spans[0].s0==72.);
    CHECK(spans[0].s1==96.);
    CHECK(spans[1].s0==116.);
    CHECK(spans[1].s1==180.);
    for (const auto& deck:spans) {
        REQUIRE(deck.piers.size()>=2);
        CHECK(deck.piers.front()-deck.s0<=3.);
        CHECK(deck.s1-deck.piers.back()<=3.);
        for (auto s:deck.piers) CHECK(land.ground({s,0.})<100.);
    }
}
