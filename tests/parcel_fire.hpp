#pragma once

#include "demolition_mass.hpp"
#include "fire_panels.hpp"
#include "gen/blast_facade.hpp"
#include "gen/parcel_damage.hpp"
#include "gen/parcel_interior.hpp"
#include "gen/ruins.hpp"
#include "mesh_checks.hpp"
#include "save_data.hpp"

#include <doctest.h>

TEST_CASE("parcels: incoming air rounds meet the sloped wall, not the rectangular corner") {
    using namespace town;
    const glm::dvec2 half(9,12);
    for (auto shape:{Profile::Triangle,Profile::Splay,Profile::Skew,Profile::Bevel,
                    Profile::Court,Profile::StreetWing,Profile::RearWing})
        for (std::uint8_t tilt:{0,1,7,8,10,12,16,20,22,31}) {
            const Outline outline{shape,tilt};
            const auto r=outline.ring(-half,half);
            for (int i=0;i<r.count;++i) {
                CAPTURE(i);
                const auto v=r.next(i)-r[i];
                const auto n=glm::normalize(glm::dvec2(-v.y,v.x));
                const auto mid=.5*(r[i]+r.next(i));
                double enter=0.,leave=1.;
                CHECK(gen::parcel::clipRay(outline,half,mid+n*2.,-n*3.,enter,leave));
                CHECK(enter==doctest::Approx(2./3.));
                enter=0.;
                leave=1.;
                CHECK_FALSE(gen::parcel::clipRay(outline,half,mid+n*2.,-n,enter,leave));
                CHECK_FALSE(gen::parcel::clipRay(outline,half,mid+n,v,enter,leave));
            }
        }
}

TEST_CASE("parcels: thermal vents, broken outer bays and collapsed decks follow the same angles") {
    using namespace gen;
    using town::Profile;
    const grid::CellCoord cell{-8311,13725};
    const auto origin=grid::cellOrigin(cell);
    for (auto shape:{Profile::Triangle,Profile::Skew,Profile::Bevel,
                     Profile::StreetWing,Profile::RearWing}) for (std::uint8_t tilt:{8,10,12,20,22,27}) {
        CAPTURE(tilt);
        CAPTURE(int(shape));
        Placement p;
        p.seed=42;
        p.type=BuildingType::Loft;
        p.rowFloors=4;
        p.centre={112,83};
        p.forward={.6f,.8f};
        p.base=14.f;
        p.footing=13.25f;
        p.lot={{-11,-9},{11,9}};
        p.outline={shape,tilt};
        p.footprint=footprintOf(p.model());
        auto room=interiorPlan(p,origin);
        REQUIRE(room);
        const auto& f=room->floors[1];
        const auto walls=parcel::walls(f.bounds,p.outline,f.base);
        const auto& face=walls[walls.count-1];
        const auto y=.5f*(f.top-f.base);
        const auto hit=face.frame.at(face.width*.5f,y);
        const auto raised=fire::ignite(p,cell,room->world(hit),.5);
        REQUIRE(raised.levels.size()==1);
        CHECK(raised.outline.shape==shape);
        CHECK(raised.view.steel);
        const auto bays=fire::panels(raised,raised.view,false);
        REQUIRE(bays.size()==1);
        CHECK(std::abs(glm::dot(bays.front().hit-hit,face.frame.out))<.001f);
        const auto street=fire::ignite(p,cell,room->world(hit-glm::vec3(0,f.base,0)),.5);
        CHECK_FALSE(street.vents.empty());
        const auto broken=fire::panels(street,street.view,true);
        REQUIRE_FALSE(broken.empty());
        for (const auto& vent:broken) {
            const glm::vec2 at(vent.hit.x,vent.hit.z);
            CHECK(vent.glassOnly);
            CHECK(glm::distance(at,parcel::nearestEdge(f.bounds,p.outline,at))<.001f);
        }

        const fire::Breach hole{hit,f.base,f.top,1.58f,true};
        auto s=raised.view;
        s.stage=fire::Stage::Scorched;
        s.breaches.assign(fire::kSlabFailureHits,hole);
        room->breaches=s.breaches;
        std::vector<blast::Opening> edges;
        blast::exposures(edges,f.bounds,f.base,f.top,hole,p.outline);
        REQUIRE(edges.size()==1);
        const auto& e=edges[0];
        CHECK(e.frame.out==face.frame.out);
        CHECK(e.hi-e.lo==doctest::Approx(2.f*hole.radius));
        int posts=0;
        blast::supportColumns(*room,1,[&](const blast::Opening& open,float x) {
            ++posts;
            CHECK(open.frame.out==face.frame.out);
            CHECK(std::abs(x-face.width*.5f)>1.f);
        });
        CHECK(posts==2);
        const auto& level=raised.levels[0];
        const auto area=parcel::deckArea(f.bounds,p.outline,blast::rim);
        CHECK(area>50.f);
        CHECK(area<parcel::deckArea(f.bounds,{},blast::rim));
        CHECK(fire::debris::newWall(level,s.breaches,0,p.outline)==doctest::Approx(
              2.f*hole.radius*(f.top-f.base)*fire::debris::facade));
        CHECK(fire::debris::newWall(level,s.breaches,1,p.outline)==0.f);
        CHECK(fire::debris::deck(level,s.breaches,2,p.outline)==0.f);
        CHECK(fire::debris::deck(level,s.breaches,3,p.outline)==doctest::Approx(
              area*blast::slabDepth*fire::debris::concrete));
        const auto deck=interiorShell(*room,1);
        mesh_checks::checkValid(deck.mesh);
        const auto r=p.outline.ring(f.bounds.min,f.bounds.max);
        const auto inner=parcel::inset(r,blast::rim);
        for (const auto& v:deck.collision.triangles) {
            const auto q=room->local(glm::dvec3(v)+glm::dvec3(origin.x,0,origin.y));
            CHECK(r.contains({q.x,q.z},-.001f));
            if (std::abs(q.y-f.base)<.001f) CHECK_FALSE(inner.contains({q.x,q.z},.001f));
        }

        for (int lod:{0,1,2}) {
            std::vector<Vertex> frame;
            MeshBuilder surface(frame);
            // Start the breach directly at an acute or obtuse corner.
            auto edge=e;
            edge.lo=0;
            edge.hi=std::min(e.wallWidth,3.8f);
            blast::frameOpening(surface,edge,false,lod,p.seed);
            mesh_checks::checkValid(frame);
            for (const auto& v:frame)
                CHECK(parcel::distance(f.bounds,p.outline,{v.pos.x,v.pos.z})<.43f);
        }
        std::vector<Vertex> rubble;
        MeshBuilder m(rubble);
        CellColliders collision;
        rubbleWall(&m,&collision,p,s,*room,2);
        REQUIRE_FALSE(rubble.empty());
        mesh_checks::checkValid(rubble);
        REQUIRE(rubble.size()==collision.triangles.size());
        for (std::size_t i=0;i<rubble.size();++i) {
            const auto at=room->world(rubble[i].pos);
            const auto q=glm::dvec3(collision.triangles[i])+glm::dvec3(origin.x,0,origin.y);
            CHECK(glm::distance(q,at)<.0001);
        }
    }
}

TEST_CASE("parcels: active fires keep their profile and full slot through regional saves") {
    saves::Region data;
    for (int k=0;k<8;++k) for (int tilt:{0,5,8,10,12,20,21,22,31}) {
        auto& b=data.fires.emplace_back();
        b.outline={town::Profile(k),std::uint8_t(tilt)};
        b.slot=std::size_t(999999-k*32-tilt);
    }
    const auto bytes=saves::encode(data);
    saves::Region copy;
    REQUIRE(saves::decode(bytes,copy));
    REQUIRE(copy.fires.size()==data.fires.size());
    for (std::size_t i=0;i<data.fires.size();++i) {
        const auto& a=data.fires[i];
        const auto& b=copy.fires[i];
        CHECK(a.slot==b.slot);
        CHECK(a.outline.shape==b.outline.shape);
        CHECK(a.outline.tilt==b.outline.tilt);
    }
    for (auto& b:data.fires) b.outline={};
    const auto legacy=saves::encode(data);
    CHECK(legacy.size()==bytes.size());
    REQUIRE(saves::decode(legacy,copy));
    for (const auto& b:copy.fires) CHECK_FALSE(b.outline.angular());
}
