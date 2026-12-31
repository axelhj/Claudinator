#pragma once

#include "gen/tower_crowns.hpp"
#include "mesh_checks.hpp"

#include <doctest.h>
#include <limits>
#include <set>

TEST_CASE("tower crowns keep a stair opening, a clear exit and a distinct silhouette at each detail level") {
    using namespace gen;
    using towers::Style;
    for (int seed=0;seed<6;++seed) {
        const float span=seed%2 ? 19.f : 8.7f;
        const Footprint lot{{-span,-span-1.6f},{span,span+1.6f}};
        auto p=randomBuilding(BuildingType::HighRise,seed,lot,0).highRise;
        const auto sections=highRiseSections(p);
        REQUIRE_FALSE(sections.empty());
        const auto& top=sections.back();
        const float y=top.base+facadeHeight(top.facade);
        const auto size=top.box.size();
        bool returning=false;
        const auto stairs=towerStair(p,sections,returning);
        const float x=returning ? .5f*(stairs.centre().x+stairs.max.x) : stairs.centre().x;
        const float z=returning ? stairs.min.y : stairs.max.y;
        const glm::vec3 door(x,y,z+(returning ? -.3f : .3f));
        const glm::vec3 lo=door+glm::vec3(-.2f,.1f,-.42f),hi=door+glm::vec3(.2f,2.02f,.42f);
        std::array<std::set<std::size_t>,3> detail;
        for (auto style:{Style::Deco,Style::Sail,Style::Arcade,Style::Truss,Style::Pagoda,Style::Lantern,Style::Twins}) {
            CAPTURE(seed);
            CAPTURE(int(style));
            p.crownHeight=seed%2 ? 18.f : 4.f;
            p.crown=style==Style::Lantern ? Crown::Spire : style==Style::Sail || style==Style::Truss ||
                    style==Style::Twins ? Crown::Flat : Crown::Stepped;
            const auto plant=towerPlant(top.box,stairs,y,p.crown);
            REQUIRE((plant.min.x>stairs.max.x+.9f || plant.max.x<stairs.min.x-.9f));
            auto count=std::numeric_limits<std::size_t>::max();
            for (int lod=0;lod<3;++lod) {
                CAPTURE(lod);
                std::vector<Vertex> vertices;
                MeshBuilder mesh(vertices);
                towers::roof(mesh,p,sections,y,lod,style);
                mesh_checks::checkValid(vertices);
                CHECK(vertices.size()<count);
                count=vertices.size();
                float peak=y,deck=0;
                bool clear=true,inside=true;
                std::size_t cap=0;
                for (const auto& v:vertices) {
                    const glm::vec2 at(v.pos.x,v.pos.z);
                    // The coping projects five centimetres past the wall.
                    if (glm::any(glm::lessThan(at,top.box.min-.051f)) ||
                        glm::any(glm::greaterThan(at,top.box.max+.051f))) inside=false;
                    peak=std::max(peak,v.pos.y);
                    cap+=v.pos.y>plant.max.y+.5f;
                }
                CHECK(inside);
                CHECK(peak>=plant.max.y+p.crownHeight-.02f);
                CHECK(peak<plant.max.y+p.crownHeight+.24f);
                CHECK(cap>0);
                detail[lod].insert(cap);
                if (lod>=2) continue;
                mesh_checks::forEachTriangle(vertices,[&](const Vertex& a,const Vertex& b,const Vertex& c) {
                    const auto low=glm::min(a.pos,glm::min(b.pos,c.pos));
                    const auto high=glm::max(a.pos,glm::max(b.pos,c.pos));
                    if (low.y==y && high.y==y && a.normal.y>.99f)
                        deck+=mesh_checks::triArea(a,b,c);
                    if (glm::all(glm::lessThan(low,hi)) && glm::all(glm::greaterThan(high,lo))) clear=false;
                });
                CHECK(clear);
                CHECK(deck==doctest::Approx(size.x*size.y-stairs.size().x*stairs.size().y));
            }
        }
        for (const auto& counts:detail) CHECK(counts.size()>=6);
    }
}
