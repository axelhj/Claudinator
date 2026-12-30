#pragma once

#include "gen/interior.hpp"
#include "gen/parcel_geometry.hpp"
#include "plots.hpp"

#include <doctest.h>

// First verify the unfitted regional prototype, then reconstruct the
// street-specific house. Its final foundation must agree exactly with
// the placement and fit the lot, even on a shared or oblique boundary.
inline int checkMediterraneanHome(const gen::Placement& p,const town::Plot& lot,glm::dvec2 origin) {
    using namespace gen;
    const auto prototype=randomBuilding(p.type,p.seed,p.lot,0,true,p.avenue);
    const auto& original=prototype.office.facade;
    CHECK(original.frenchBalconies);
    CHECK(original.floors>=(p.avenue ? 5 : 3));
    CHECK(original.floors<=(p.avenue ? 7 : 4));
    CHECK(original.a.height>2.2f);
    CHECK(original.a.sill<.3f);
    CHECK_FALSE(randomBuilding(p.type,p.seed,p.lot,0).office.facade.frenchBalconies);

    const auto model=p.model();
    const auto& f=model.office.facade;
    const auto declared=model.office.outline;
    CHECK(declared.shape==p.outline.shape);
    CHECK(int(declared.tilt)==int(p.outline.tilt));
    if (p.apartments) {
        CHECK(model.office.apartments);
        CHECK_FALSE(model.office.shops);
        CHECK(f.floors==p.apartments);
        CHECK(f.floors>=3);
        CHECK(f.floors<=11);
        CHECK(f.a.glass==Glass::Home);
    } else {
        CHECK(f.frenchBalconies);
        CHECK(f.a.height>2.2f);
        CHECK(f.a.sill<.3f);
        CHECK(f.floors==(p.rowFloors ? int(p.rowFloors) : original.floors));
        REQUIRE(f.floors>=3);
        REQUIRE(f.floors<=7);
        CHECK(p.avenue==(f.floors>4));
    }
    CHECK(footprintOf(model).min==p.footprint.min);
    CHECK(footprintOf(model).max==p.footprint.max);
    if (!p.rowFloors) CHECK(footprintOf(prototype).size()==p.footprint.size());

    if (declared.paired()) CHECK(lot.outline.shape==town::Profile::Court);
    else CHECK(lot.outline.shape==declared.shape);
    const auto boundary=lot.boundary();
    const glm::vec2 side(p.forward.y,-p.forward.x);
    for (auto v:declared.ring(p.footprint.min,p.footprint.max)) {
        const auto corner=origin+glm::dvec2(p.centre+side*v.x+p.forward*v.y);
        CHECK(boundary.contains(corner,-.005));
    }
    const auto room=interiorPlan(p,origin);
    REQUIRE(room);
    CHECK(room->aperture.x>.42f);
    REQUIRE(room->stairs);
    CHECK(int(room->floors.size())==f.floors);
    const auto stair=*room->stairs;
    for (float x:{stair.min.x,stair.max.x}) for (float z:{stair.min.y,stair.max.y})
        CHECK(parcel::inside(p.footprint,p.outline,{x,z},-.001f));
    return p.apartments ? 0 : f.floors;
}
