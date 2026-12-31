#pragma once

#include "gen/interior.hpp"
#include "gen/tower_finish.hpp"
#include "mesh_checks.hpp"

#include <array>
#include <set>

TEST_CASE("tower designs: seven office silhouettes have fitted bays, working cores and matching physics") {
    using namespace gen;
    using namespace gen::towers;
    std::array<int,8> tall{},shorter{};
    std::set<std::array<int,5>> outlines;
    std::set<std::array<int,4>> palettes;
    for (unsigned seed=0;seed<512;++seed) {
        Placement site;
        site.seed=seed;
        site.type=BuildingType::HighRise;
        site.lot={{-18.f,-20.f},{18.f,20.f}};
        site.centre={128.f,128.f};
        const auto p=site.model().highRise;
        const auto s=style(p);
        if (s==Style::Classic) continue;
        CAPTURE(seed);
        CAPTURE(int(s));
        const auto index=std::size_t(s);
        const auto sections=highRiseSections(p);
        REQUIRE(sections.size()>=2);
        if (p.floors<16) ++shorter[index];
        else ++tall[index];
        const float minimum=p.floors<16 ? 12.99f : 19.99f;
        int n=0;
        for (const auto& section:sections) {
            const auto size=section.box.size();
            CHECK(std::min(size.x,size.y)>=minimum);
            n+=section.facade.floors;
        }
        CHECK(n==p.floors+(p.podium ? p.podiumFacade.floors : 0));
        if (p.floors<16 || tall[index]!=1) continue;

        const auto again=site.model().highRise;
        REQUIRE(style(again)==s);
        const auto& tower=sections[1];
        const auto dims=[](float v){return int(std::round(v*100));};
        const auto a=tower.box.min-p.box.min,b=p.box.max-tower.box.max;
        const auto palette=finish(s);
        palettes.insert({int(p.tower.a.kind),dims(p.tower.bay),dims(palette.trim.tint.r),dims(palette.trim.tint.b)});
        const auto plan=interiorPlan(site,{});
        REQUIRE(plan);
        REQUIRE(plan->stairs);
        REQUIRE(plan->shaft);
        REQUIRE(int(plan->floors.size())==n);
        REQUIRE(plan->aperture.x>.4f);
        const auto boxes=buildingBoxes(site);
        const auto rooms=interiorCollision(*plan,0);
        std::size_t extensions=0;
        const auto& base=sections.front();
        CHECK(base.box.max.y==p.box.max.y);
        CHECK(base.box.min.y>p.box.min.y+2.f);
        rear(s,base,0,[&](const Wing& wing) {
            ++extensions;
            const auto bounds=wing.bounds();
            CHECK(bounds.min.z>=p.box.min.y);
            CHECK(bounds.max.z<=base.box.min.y+.001f);
            const auto centre=(bounds.min+bounds.max)*.5f+glm::vec3(128,0,128);
            const auto same=[&](const auto& b){return glm::distance(b.centre,centre)<.003f;};
            CHECK(std::any_of(boxes.begin(),boxes.end(),same));
            CHECK(std::any_of(rooms.boxes.begin(),rooms.boxes.end(),same));
        });
        REQUIRE(extensions>0);
        const auto ground=extensions;
        for (std::size_t i=1;i<sections.size();++i) {
            wings(s,sections[i],sections[i-1].box,[&](const Wing& wing) {
                ++extensions;
                const auto shape=wing.bounds();
                const auto lo=shape.min,hi=shape.max;
                CHECK(lo.x>=p.box.min.x-.001f);
                CHECK(lo.z>=p.box.min.y-.001f);
                CHECK(hi.x<=p.box.max.x+.001f);
                CHECK(hi.z<=p.box.max.y+.001f);
                CHECK(lo.y>=plan->floors.front().top-.001f);
                const auto centre=(lo+hi)*.5f+glm::vec3(128,0,128);
                const auto match=[&](const auto& box) {
                    return glm::length(box.centre-centre)<.004f &&
                           glm::length(box.half-.5f*(hi-lo))<.004f;
                };
                CHECK(std::any_of(boxes.begin(),boxes.end(),match));
                CHECK(std::any_of(rooms.boxes.begin(),rooms.boxes.end(),match));
            });
        }
        REQUIRE(extensions>ground);
        CHECK(boxes.size()==sections.size()+extensions);
        outlines.insert({dims(a.x),dims(a.y),dims(b.x),dims(b.y),int(extensions)});
        std::size_t near=0;
        for (int lod:{0,1,2}) {
            CAPTURE(lod);
            std::vector<Vertex> vertices;
            MeshBuilder m(vertices);
            generateHighRise(m,p,lod);
            mesh_checks::checkValid(vertices);
            if (!lod) near=vertices.size();
            else CHECK(vertices.size()<near);
            bool inside=true;
            float peak=0.f;
            for (const auto& v:vertices) {
                peak=std::max(peak,v.pos.y);
                // Allow the same ground-floor canopy overhang as the lot test.
                const float extra=v.pos.y<=p.tower.groundHeight+.1f ? .5f : .01f;
                if (std::abs(v.pos.x)>18.f+extra || std::abs(v.pos.z)>20.f+extra) inside=false;
            }
            CHECK(inside);
            CHECK(peak>plan->floors.back().top+5.f);
        }
    }
    for (int i=1;i<=7;++i) {
        CHECK(tall[i]>0);
        CHECK(shorter[i]>0);
    }
    CHECK(outlines.size()==7);
    CHECK(palettes.size()==7);
}
