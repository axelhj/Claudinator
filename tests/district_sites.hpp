#pragma once

#include "district_shapes.hpp"
#include "gen/parcel_sites.hpp"

#include <map>

TEST_CASE("parcels: street corners and rear addresses occupy their own legal lots" * doctest::test_suite("full")) {
    using namespace town;
    const auto& plan=planOf(planet(42).front());
    std::array<int,8> profiles{};
    int six=0,seven=0,curved=0,tight=0,clusters=0;
    int proposed=0,occupied=0,wide=0,paired=0,frontCuts=0,angled=0;
    for (const auto& city:plan.metro().metros()) {
        const auto tile=plan.layout(layoutAt(city.centre));
        REQUIRE(tile);
        const blocks::CrossStreets streets(tile->streets);
        const auto before=curved;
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
                six+=p.outline.sides()==6;
                seven+=p.outline.sides()==7;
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
            if (street->outline.curved()) {
                CHECK(blocks::windingCity(city));
                ++curved;
                tight+=width<1.2f;
                CHECK(width>=1.05f);
                CHECK(width<=2.65f);
            } else CHECK(width>=3.19f);
        }
        clusters+=curved>before;
    }
    MESSAGE("Six and seven corner sites ",six,", ",seven,", ",paired-curved," straight alleys, ",
            curved," winding in ",clusters," cities with ",tight," single file passages");
    CHECK(six>10);
    CHECK(seven>10);
    CHECK(curved>40);
    CHECK(tight>0);
    CHECK(paired-curved>curved);
    CHECK(clusters>=3);
    CHECK(std::size_t(clusters)<plan.metro().metros().size());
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

TEST_CASE("parcels: court paving follows the hill across cell seams and leaves a clear stair mouth") {
    using namespace gen;
    using namespace town;
    const auto ground=[](double x,double z) { return 18.+.07*(x-32.)-.06*(z-32.); };
    const auto area=[](const Placement& p) {
        return parcel_checks::area(p.outline.ring(p.footprint.min,p.footprint.max));
    };
    Plot plot;
    plot.hood=1;
    plot.rowFloors=6;
    plot.size={29.,34.};
    plot.front={.6,.8};
    plot.centre={31.625,32.375};
    Neighbourhood hood;
    const PlotRef ref{&plot,&hood,-2};
    int peak[2]{};
    for (auto shape:{Profile::Triangle,Profile::Splay,Profile::Bevel,Profile::Court})
        for (std::uint8_t tilt:{0,7,8,9,10,11,12,13,16,20,22,31}) {
            INFO("shape ",int(shape),", tilt ",int(tilt));
            plot.outline={shape,tilt};
            const bool pair=shape==Profile::Court;
            auto p=pair ? parcel::wing(ref,{},true) : parcel::address(ref,{},shape);
            p.footprint=footprintOf(p.model());
            p.base=18.f;
            p.footing=17.25f;
            const auto back=parcel::wing(ref,{},false);
            const bool hole=armoury::fits(p);
            CHECK(hole==(pair && tilt>=16));
            const double site=parcel_checks::area(plot.boundary());
            const double net=site-area(p)-(pair ? area(back) : 0.)-
                             (hole ? 2.*armoury::halfRun*armoury::width : 0.);
            const auto side=glm::vec2(p.forward.y,-p.forward.x);
            for (int lod:{0,1}) {
                int count=0,iron=0;
                double surface=0.,lip=0.;
                for (double x:{0.,32.}) for (double z:{0.,32.}) {
                    std::vector<Vertex> land;
                    TerrainSurface height(land,4,32.);
                    const auto point=[&](float i,float j) {
                        return Vertex{{i,float(ground(x+i,z+j)),j},{0,1,0},{},{},0,0};
                    };
                    for (int j=0;j<32;j+=8) for (int i=0;i<32;i+=8) {
                        height.quadOffsets.push_back(land.size());
                        for (auto v:{point(i,j),point(i,j+8),point(i+8,j),point(i+8,j),point(i,j+8),point(i+8,j+8)})
                            land.push_back(v);
                    }
                    height.quadOffsets.push_back(land.size());
                    std::vector<Vertex> mesh;
                    const auto c=plot.centre-glm::dvec2(x,z);
                    const parcel::Paving paving{mesh,height,c,side,p.forward,lod};
                    paving.draw(p,pair ? &back : nullptr);
                    if (pair) paving.draw(back,nullptr);
                    if (mesh.empty()) continue;
                    mesh_checks::checkValid(mesh);
                    if (hole) {
                        // Re-cutting the terrain must leave the pre-cut
                        // paving alone, even at coarse float precision.
                        auto shifted=mesh;
                        for (auto& v:shifted) v.pos+=glm::vec3(188,0,188);
                        auto owner=p;
                        owner.centre=glm::vec2(c)+188.f;
                        REQUIRE(armoury::fits(owner));
                        armoury::cut(shifted,owner);
                        CHECK(shifted.size()==mesh.size());
                        mesh_checks::checkValid(shifted,.995f);
                    }
                    count+=int(mesh.size()/3);
                    const auto local=[&](const Vertex& v) {
                        const auto d=glm::vec2(glm::dvec2(v.pos.x,v.pos.z)-c);
                        return glm::vec2(glm::dot(d,side),glm::dot(d,p.forward)-p.footprint.min.y);
                    };
                    for (const auto& v:mesh) {
                        CHECK(std::abs(v.pos.y-ground(x+v.pos.x,z+v.pos.z)-(lod ? .052 : .016))<.00002);
                        const auto q=local(v);
                        if (v.material==unsigned(Material::Aluminum)) {
                            ++iron;
                            CHECK(pair);
                            CHECK(std::abs(q.x)>armoury::halfRun+1.4f);
                            if (p.outline.curved()) {
                                const parcel::Bend bend(p,back);
                                const auto middle=bend.middle(q.x)-p.footprint.min.y;
                                CHECK(std::abs(q.y-middle)<.27f);
                            } else CHECK(std::abs(q.y+parcel::alleyWidth(p.outline)*.5f)<.177f);
                        }
                        if (!hole) continue;
                        CHECK_FALSE((std::abs(q.x)<armoury::halfRun-.0001f &&
                                    q.y> -armoury::width+.0001f && q.y<-.0001f));
                    }
                    mesh_checks::forEachTriangle(mesh,[&](const auto& a,const auto& b,const auto& c) {
                        surface+=mesh_checks::triCross(a,b,c).y*.5;
                        if (!hole) return;
                        const glm::vec2 q[]{local(a),local(b),local(c)};
                        for (int i=0;i<3;++i) {
                            const auto u=q[i],v=q[(i+1)%3];
                            if (std::abs(u.x+armoury::halfRun)>.0001f || std::abs(v.x+armoury::halfRun)>.0001f)
                                continue;
                            lip+=std::abs(std::clamp(u.y,-armoury::width,0.f)-std::clamp(v.y,-armoury::width,0.f));
                        }
                    });
                }
                if (pair) {
                    if (lod) CHECK((iron>=12 && iron<90));
                    else CHECK(iron>=90);
                } else CHECK(iron==0);
                CHECK(std::abs(surface-net)<.003);
                if (hole) CHECK(std::abs(lip-armoury::width)<.0001);
                peak[lod]=std::max(peak[lod],count);
            }
        }
    MESSAGE("four terrain cells, peak paving triangles per lot ",peak[0],"/",peak[1]);
    CHECK(peak[0]<650);
    CHECK(peak[1]<550);
}
