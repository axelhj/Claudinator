#pragma once

#include "gen/distant_building.hpp"
#include "gen/foundation.hpp"
#include "gen/interior.hpp"
#include "gen/parcel_house.hpp"
#include "gen/parcel_interior.hpp"
#include "gen/street_shell.hpp"
#include "mesh_checks.hpp"

#include <array>

namespace parcel_checks {

using town::Profile;
constexpr Profile shapes[]{Profile::Triangle,Profile::Splay,Profile::Skew,Profile::Bevel,
                           Profile::Court,Profile::StreetWing,Profile::RearWing};

template<class T>
T area(const town::ParcelRing<T>& ring) {
    T sum=0;
    const auto cross=[](auto a,auto b){ return a.x*b.y-a.y*b.x; };
    for (int i=0;i<ring.count;++i) {
        const auto v=ring.next(i)-ring[i],u=ring[i]-ring[i ? i-1 : ring.count-1];
        CHECK(cross(u,v)<T(0));
        sum-=cross(ring[i]-ring[0],ring.next(i)-ring[0]);
    }
    return sum*T(.5);
}

void checkCore(gen::Footprint box,const gen::parcel::Ring& ring,float clearance) {
    for (float x:{box.min.x,box.max.x}) for (float z:{box.min.y,box.max.y})
        CHECK(ring.contains({x,z},clearance));
}

gen::Placement placement(town::Outline outline,std::uint64_t seed,bool warm) {
    gen::Placement p;
    p.type=gen::BuildingType::Loft;
    p.rowFloors=std::uint8_t(3+seed%5);
    p.seed=seed;
    p.mediterranean=warm;
    p.centre={84.5f,102.7f};
    p.forward={-.8f,.6f};
    p.outline=outline;
    p.base=21.52f;
    p.footing=p.base-.68f;
    p.lot={{-8.8f,-9.6f},{8.8f,9.6f}};
    p.footprint=gen::footprintOf(p.model());
    return p;
}

} // namespace parcel_checks

TEST_CASE("parcels: convex lots contain their angled foundations, stairs and service cores at either hand") {
    using namespace parcel_checks;
    using namespace gen;
    for (auto shape:shapes) for (int tilt=0;tilt<=31;++tilt) {
        CAPTURE(int(shape));
        CAPTURE(tilt);
        const town::Outline g{shape,std::uint8_t(tilt)};
        town::Plot lot;
        lot.centre={5238467.38,-1425101.72};
        lot.front={-.8,.6};
        lot.size={18.+tilt*.46,19.+tilt*.245};
        lot.outline=g;
        const auto boundary=lot.boundary();
        CHECK(boundary.count==g.sides());
        const auto ratio=area(boundary)/(lot.size.x*lot.size.y);
        CHECK(ratio>.4999);
        CHECK(ratio<.995);
        if (shape==Profile::Triangle) CHECK(ratio==doctest::Approx(.5));
        const auto half=glm::vec2(lot.size*.5);
        const auto box=parcel::housePad({-half,half});
        const auto outline=g.ring(box.min,box.max);
        for (auto v:outline)
            CHECK(boundary.contains(lot.centre+lot.front*double(v.y)+lot.right()*double(v.x),.04));
        const auto core=parcel::core(box,g);
        checkCore(core,outline,-.001f);
        const auto lower=parcel::inset(outline,.82f);
        for (auto v:lower) CHECK(outline.contains(v,.818f));
        CHECK(area(lower)<area(outline));
        const auto sides=parcel::walls(box,g,15.f);
        REQUIRE(sides.count==g.sides());
        int side=0;
        for (const auto& w:sides) {
            CHECK(glm::distance(w.frame.at(w.width,0),parcel::at(outline.next(side),15.f))<.0001f);
            CHECK(glm::dot(w.frame.out,parcel::at(core.centre(),15.f)-w.frame.origin)<0.f);
            ++side;
        }
    }
}

TEST_CASE("parcels: all angular fronts keep the same entrances and occupied floors through the LODs") {
    using namespace parcel_checks;
    using namespace gen;
    std::array<std::size_t,3> peaks{};
    float worstTrim=0;
    for (auto shape:shapes) for (int tilt:{0,8,10,12,13,16,20,22,31}) {
        CAPTURE(int(shape));
        CAPTURE(tilt);
        const auto p=placement({shape,std::uint8_t(tilt)},std::uint64_t(141+tilt),tilt%2==1);
        const auto model=p.model();
        const auto outline=p.outline.ring(p.footprint.min,p.footprint.max);
        const auto store=interiorPlan(p,{1234567.,-2425801.}).value();
        CHECK(store.use==InteriorUse::Shop);
        CHECK(store.apartments);
        CHECK(store.outline.shape==shape);
        CHECK(store.floors.size()==p.rowFloors);
        CHECK(std::abs(store.door.x-(outline[0].x+outline[1].x)*.5f)<.015f);
        CHECK(store.door.z==p.footprint.max.y);
        CHECK(store.aperture.x>.45f);
        REQUIRE(store.stairs);
        checkCore(*store.stairs,outline,.28f);
        for (int i:{0,1}) {
            const auto rooms=interiorLayout(store,i);
            const auto use=i ? RoomUse::Bedroom : RoomUse::Sales;
            CHECK(std::any_of(rooms.rooms.begin(),rooms.rooms.end(),[&](const auto& r){ return r.use==use; }));
            for (const auto& part:rooms.parts)
                checkCore({{part.lo.x,part.lo.z},{part.hi.x,part.hi.z}},outline,.18f);
        }
        const auto shell=interiorShell(store,1);
        mesh_checks::checkValid(shell.mesh);
        CHECK_FALSE(shell.collision.triangles.empty());
        for (const auto& v:shell.mesh)
            worstTrim=std::max(worstTrim,parcel::distance(p.footprint,p.outline,{v.pos.x,v.pos.z}));
        std::vector<Vertex> mesh;
        MeshBuilder m(mesh);
        foundation(m,p,model,0,false,-.68f);
        mesh_checks::checkValid(mesh);
        mesh_checks::checkOutward(mesh,parcel::at(parcel::core(p.footprint,p.outline).centre(),-.34f));
        CHECK(mesh_checks::volume(mesh)==doctest::Approx(area(outline)*.68f).epsilon(.0001));
        for (int lod=0;lod<3;++lod) {
            mesh.clear();
            if (lod==2) addDistantBuilding(m,p,model);
            else generateBuilding(m,model,lod);
            peaks[lod]=std::max(peaks[lod],mesh.size()/3);
            // The eight-sided fan hubs retain their smooth unit normals.
            mesh_checks::checkValid(mesh,lod ? .999f : .92f);
            const auto sides=parcel::walls(p.footprint,p.outline,0);
            for (const auto& side:sides)
                CHECK(std::any_of(mesh.begin(),mesh.end(),[&](const Vertex& v) {
                    return glm::dot(v.normal,side.frame.out)>.999f && std::abs(v.pos.y)<.01f &&
                           std::abs(glm::dot(v.pos-side.frame.origin,side.frame.out))<.01f;
                }));
        }
    }
    MESSAGE("shop peaks in triangles ",peaks[0],", ",peaks[1],", ",peaks[2],". Exposed lining ",worstTrim," m");
    CHECK(peaks[0]<32000);
    CHECK(peaks[1]<2400);
    CHECK(peaks[2]<144);
    CHECK(worstTrim<.025f);
}
