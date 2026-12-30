#pragma once

#include "district_shapes.hpp"
#include "gen/parcel_sites.hpp"

#include <map>

TEST_CASE("parcels: street corners and rear addresses occupy their own legal lots" * doctest::test_suite("full")) {
    using namespace town;
    const auto& plan=planOf(planet(42).front());
    std::array<int,8> profiles{};
    int proposed=0,occupied=0,wide=0,paired=0,frontCuts=0,angled=0;
    for (const auto& city:plan.metro().metros()) {
        const auto tile=plan.layout(layoutAt(city.centre));
        REQUIRE(tile);
        const blocks::CrossStreets streets(tile->streets);
        std::map<std::uint64_t,std::vector<gen::Placement>> cells;
        for (std::size_t i=0;i<tile->plots.size();++i) {
            const auto& p=tile->plots[i];
            if (!p.outline.angular()) continue;
            ++proposed;
            CAPTURE(i);
            INFO("lot ",p.centre.x,", ",p.centre.y,", shape ",int(p.outline.shape));
            CHECK_FALSE(tile->hoods[p.hood].oldTown);
            CHECK_FALSE(p.park);
            CHECK(p.parking==ParkingUse::None);
            const auto edge=streets.beside(p);
            if (!p.cornerShop && p.outline.shape!=Profile::Court) {
                REQUIRE(edge.found);
                ++angled;
                if (p.outline.shape==Profile::Bevel) {
                    CHECK(edge.right==(p.outline.tilt<16));
                    CHECK(edge.front==p.outline.frontCut());
                }
            }

            const auto cell=grid::cellAt(p.centre.x,p.centre.y);
            const auto origin=grid::cellOrigin(cell);
            const auto id=grid::key(cell);
            if (!cells.contains(id)) cells[id]=gen::planCell(plan,cell);
            const auto boundary=p.boundary();
            const gen::Placement *street=nullptr,*rear=nullptr;
            for (const auto& b:cells[id]) if (b.plot==-int(i)-2) {
                const auto shape=b.outline.shape;
                const auto side=glm::vec2(b.forward.y,-b.forward.x);
                const auto project=[&](glm::vec2 q) { return origin+glm::dvec2(b.centre+side*q.x+b.forward*q.y); };
                REQUIRE(b.outline.angular());
                CHECK(b.outline.tilt==p.outline.tilt);
                CHECK(b.type==gen::BuildingType::Loft);
                CHECK(b.base>=b.footing);
                CHECK(b.walk.width>0);
                CHECK(b.walk.gate.y>b.walk.start.y);
                const auto room=gen::interiorPlan(b,origin);
                REQUIRE(room);
                CHECK(room->stairs.has_value());
                CHECK(room->aperture.x>.45f);
                CHECK(room->use==gen::InteriorUse::Shop);
                CHECK(room->floors.size()==b.rowFloors);
                for (auto q:b.outline.ring(b.footprint.min,b.footprint.max)) {
                    const auto v=project(q);
                    CHECK(boundary.contains(v,.005));
                    if (!b.outline.paired()) continue;
                    // Both passages stay open from the street to the rear court.
                    CHECK(segmentDistance(v,boundary[0],boundary[3])>1.8);
                    CHECK(segmentDistance(v,boundary[1],boundary[2])>1.8);
                }
                if (shape==Profile::RearWing) {
                    REQUIRE(!rear);
                    rear=&b;
                    CHECK(boundary.contains(project(b.walk.gate),.1));
                    continue;
                }
                REQUIRE(!street);
                street=&b;
                const auto exit=origin+glm::dvec2(b.centre+b.walk.at(1.f)+b.walk.front*b.walk.verge);
                double gap=1e6;
                for (const auto& road:tile->streets.roads)
                    for (std::size_t j=1;j<road.pts.size();++j)
                        gap=std::min(gap,segmentDistance(exit,road.pts[j-1],road.pts[j])-road.halfCorridor());
                CHECK(gap<1.3);
                ++profiles[int(shape)];
                frontCuts+=b.outline.frontCut();
            }
            if (!street) {
                CHECK_FALSE(rear);
                continue;
            }
            ++occupied;
            if (street->outline.shape!=Profile::StreetWing) {
                CHECK_FALSE(rear);
                CHECK(street->outline.shape==p.outline.shape);
                continue;
            }
            REQUIRE(rear);
            ++paired;
            wide+=street->outline.tilt>=16;
            CHECK(p.outline.shape==Profile::Court);
            CHECK(rear->seed!=street->seed);
            CHECK(rear->forward==-street->forward);
            CHECK(rear->centre==street->centre);
            const auto width=rear->footprint.min.y+street->footprint.min.y;
            CHECK(width==doctest::Approx(gen::parcel::alleyWidth(p.outline)));
            CHECK(width>=3.19f);
        }
    }
    MESSAGE(proposed," sites, ",occupied," occupied, ",paired," pairs with ",wide,
            " wide lanes, ",angled," angular corners, ",frontCuts," chamfered shopfronts");
    CHECK(proposed>500);
    CHECK(occupied>.85*proposed);
    CHECK(angled>250);
    CHECK(frontCuts>50);
    CHECK(paired>120);
    CHECK(wide>50);
    for (auto shape:{Profile::Triangle,Profile::Splay,Profile::Skew,Profile::Bevel})
        CHECK(profiles[int(shape)]>15);
}
