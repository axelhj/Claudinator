#include "gen/aircraft.hpp"
#include "gen/airfield.hpp"
#include "gen/terrain_mesh.hpp"
#include "mesh_checks.hpp"
#include "planes.hpp"
#include "province_path.hpp"
#include "shared_plan.hpp"

#include <doctest.h>

#include <algorithm>
#include <cmath>

namespace {
constexpr auto airliner = gen::Craft::Widebody;
}

TEST_CASE("widebody jet spans sixty metres and has paired tyres and three-axle bogies") {
    const auto spec=gen::craftSpec(airliner);
    CHECK(gen::jet(airliner));
    CHECK_FALSE(gen::armed(airliner));
    CHECK(gen::craftProp(airliner).empty());
    for (bool cockpit : {false,true}) {
        const auto body=gen::craftBody(airliner,cockpit);
        mesh_checks::checkValid(body,.3f);
        glm::vec3 lo(1.e5f),hi(-1.e5f);
        int panes=0;
        for (const auto& vertex : body) {
            lo=glm::min(lo,vertex.pos);
            hi=glm::max(hi,vertex.pos);
            if (vertex.material==std::uint32_t(Material::CarGlass)) ++panes;
        }
        CHECK(hi.x-lo.x>=60.f);
        CHECK(hi.z-lo.z>=64.f);
        CHECK(hi.y>17.f);
        CHECK(lo.y>.7f);
        CHECK(panes>900);
    }
    mesh_checks::checkValid(gen::craftGear(airliner));
    for (int i=0;i<gen::kCraftWheels;++i) {
        const auto leg=gen::craftWheel(spec,i);
        const auto tyres=gen::craftTyre(leg);
        mesh_checks::checkValid(tyres,.8f);
        CHECK(leg.tyres==(i ? 6 : 2));
        const auto low=std::min_element(tyres.begin(),tyres.end(),[](auto& a,auto& b) { return a.pos.y<b.pos.y; });
        CHECK(low->pos.y==doctest::Approx(0.f).epsilon(.001f));
        for (int t=0;t<leg.tyres;++t)
            CHECK(leg.centre(t).y==doctest::Approx(leg.radius));
    }
}

TEST_CASE("widebody jet takes off from the apron end of a half runway and retracts the gear") {
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t,glm::dvec2) { return 100.; });
    phys::World world;
    gen::CellColliders strip;
    strip.boxes.push_back({{0,99,1100},{30,1,1200}});
    world.addStatic(strip);
    phys::Aircraft plane(world,airliner,land,{0,100,0},0.f);
    const auto step=[&](phys::FlightInput input) {
        plane.fly(input,phys::World::kStep);
        world.step();
        plane.afterStep();
    };
    for (int i=0;i<120;++i) step({});
    REQUIRE(plane.onGround());
    CHECK(glm::length(plane.velocity())<.2f);
    const auto main=gen::craftWheel(plane.spec(),1);
    for (int t=0;t<main.tyres;t+=2) {
        float reach=5.f;
        const auto p=plane.worldPoint(main.centre(t));
        CHECK(plane.wheelOnRay(glm::vec3(p)+glm::vec3(3,0,0),{-1,0,0},reach)==1);
    }
    for (int i=0;i<60*52 && plane.onGround() && !plane.crashed();++i)
        step({.throttle=1.f,.pitch=glm::length(plane.velocity())>.9f*plane.spec().vTakeoff ? 1.f : 0.f});
    MESSAGE("Widebody takeoff after ",plane.position().z," m at ",glm::length(plane.velocity())*3.6f," km/h");
    REQUIRE_FALSE(plane.crashed());
    REQUIRE_FALSE(plane.onGround());
    CHECK(plane.position().z<1950.f);
    plane.toggleGear();
    for (int i=0;i<60*10;++i)
        step({.pitch=std::clamp((.24f-plane.forward().y)*5.f,-1.f,1.f)});
    CHECK_FALSE(plane.crashed());
    CHECK(plane.altitude()>50.f);
    CHECK(plane.gear()<.01f);
}

TEST_CASE("widebody airport has a mixed flyable fleet and doors on both sides of each passenger jet") {
    const auto& plan=plan42();
    const auto it=std::find_if(plan.airfields().begin(),plan.airfields().end(),[](const auto& a) {
        return a.widebodyAirport();
    });
    REQUIRE(it!=plan.airfields().end());
    const auto& field=*it;
    const auto at=gen::widebodyStand(field);
    const glm::dvec3 focus(at.x,field.height,at.y);
    phys::World world;
    Planes planes(world,plan);
    for (bool loaded : {false,true}) {
        if (loaded) planes.update(focus,[](auto) { return true; });
        std::vector<AircraftDraw> draws;
        planes.spectator(1.f,focus,draws);
        const auto check=[&](gen::Craft craft,glm::dvec2 pos) {
            const auto match=[&](const auto& draw) {
                return draw.craft==craft && glm::distance(pos,glm::dvec2(draw.origin.x,draw.origin.z))<.2;
            };
            CHECK(std::count_if(draws.begin(),draws.end(),match)==1);
        };
        for (int i=0;i<2;++i) {
            check(airliner,gen::widebodyStand(field,i));
            check(gen::Craft::Heli,gen::heliStand(field,i));
        }
        for (int i=0;i<5;++i) check(gen::Craft::Jet,gen::aircraftStand(field,i));
    }
    for (int i=0;i<120;++i) {
        planes.fly(phys::World::kStep);
        world.step();
        planes.afterStep();
    }
    for (int i=0;i<2;++i) {
        const auto stand=gen::widebodyStand(field,i);
        const auto lateral=glm::dvec2(-field.side.y,field.side.x);
        for (float door : gen::kWidebodyDoors) for (double side : {1.,-1.}) {
            const auto p=stand-field.side*double(door)+lateral*(4.65*side);
            const glm::dvec3 feet(p.x,field.height,p.y);
            REQUIRE(planes.enter(feet));
            REQUIRE(planes.flown()->craft()==airliner);
            CHECK(glm::dot(planes.flown()->forward(),glm::vec3(-field.side.x,0,-field.side.y))>.99f);
            const auto exit=planes.leave();
            REQUIRE(exit.has_value());
            CHECK(glm::distance(*exit,feet)<.2);
        }
        const auto pad=gen::heliStand(field,i);
        REQUIRE(planes.enter({pad.x,field.height,pad.y}));
        CHECK(planes.flown()->craft()==gen::Craft::Heli);
        CHECK(planes.leave().has_value());
    }
}

TEST_CASE("military runway ends stay out of the hub taxiway marking range") {
    const auto& plan=plan42();
    const auto& fields=plan.airfields();
    const auto a=std::find_if(fields.begin(),fields.end(),[](const auto& field){ return field.military; });
    REQUIRE(a!=fields.end());
    const auto tip=a->at(a->length*.5,0.);
    const auto cell=grid::cellAt(tip.x,tip.y);
    const auto origin=grid::cellOrigin(cell);
    std::vector<Vertex> ground;
    gen::TerrainSurface terrain(ground,gen::terrainQuads(2),grid::kCellSize);
    gen::addTerrain(ground,plan.island(),cell,2,nullptr,&terrain);
    for (int lod : {0,2}) {
        CAPTURE(lod);
        std::vector<Vertex> mesh;
        gen::addAirfields(mesh,plan,cell,lod,&terrain);
        int ends=0;
        for (const auto& v:mesh) {
            if (v.windowId!=gen::kAirfieldPavement || v.material!=std::uint32_t(Material::Concrete)) continue;
            const auto local=a->local(origin+glm::dvec2(v.pos.x,v.pos.z));
            if (std::abs(local.x-a->length*.5)>.01) continue;
            CHECK(v.uv.x<1100.f);
            ++ends;
        }
        CHECK(ends>0);
    }
}

TEST_CASE("widebody runways and taxiways have connected pavement and level grass infields") {
    using namespace town::hub;
    const auto& plan=plan42();
    int hubs=0;
    for (const auto& a:plan.airfields()) {
        if (!a.widebodyAirport()) continue;
        ++hubs;
        CAPTURE(a.centre.x); CAPTURE(a.centre.y);
        const auto paved=[&](double u,double v) {
            const auto p=a.at(u,v);
            CHECK(a.covers(p));
            CHECK(plan.onRunway(p,.001));
            CHECK(plan.island().ground(p)==doctest::Approx(a.height));
            CHECK_FALSE(plan.farmland(p));
            CHECK_FALSE(plan.nearRail(p,30.));
        };
        for (double v=-halfLength;v<=halfLength;v+=10.) {
            for (double u:{crossU-29.,crossU,crossU+29.}) paved(u,v);
            if (std::abs(v)<1500.) paved(taxiU,v);
        }
        for (double u=-2100.;u<=2100.;u+=12.) paved(u,taxiV);
        for (double u:mainExits) for (double v=taxiV;v<=0.;v+=5.) paved(u,v);
        for (double v:crossExits) for (double u=crossU;u<=taxiU;u+=5.) paved(u,v);
        for (double u=265.;u<=910.;u+=5.) paved(u,102.);
        for (double u:{525.,910.}) for (double v=0.;v<=206.;v+=5.) paved(u,v);

        for (glm::dvec2 q: {glm::dvec2(crossU,1250.),{taxiU,-760.},{780.,150.},{1230.,taxiV}}) {
            const auto p=a.at(q.x,q.y);
            const auto cell=grid::cellAt(p.x,p.y);
            const auto origin=grid::cellOrigin(cell);
            const auto solid=gen::cellColliders(plan,cell);
            bool ground=false;
            for (const auto& t:solid.triangles) {
                if (glm::distance(p,origin+glm::dvec2(t.x,t.z))>10.) continue;
                const bool edge=t.x==0 || t.z==0 || t.x==grid::kCellSize || t.z==grid::kCellSize;
                if (edge && std::abs(t.y-a.height+3.)<.001) continue;
                CHECK(t.y==doctest::Approx(a.height).epsilon(.0001));
                ground=true;
            }
            CHECK(ground);
            const auto blocked=[&](glm::vec3 local) {
                const auto at=origin+glm::dvec2(local.x,local.z);
                return a.paved(at,2.);
            };
            for (const auto& post:solid.posts) CHECK_FALSE(blocked(post.base));
            for (const auto& tree:solid.trees) CHECK_FALSE(blocked(tree.base));
            for (const auto& panel:solid.panels) CHECK_FALSE(blocked((panel.a+panel.b)*.5f));
        }

        for (const auto& road:plan.roads().roads) {
            for (std::size_t k=1;k<road.pts.size();++k) {
                const auto p=road.pts[k-1],q=road.pts[k];
                if (town::segmentDistance(a.centre,p,q)>2300.) continue;
                const int parts=std::max(1,int(std::ceil(glm::distance(p,q)/10.)));
                for (int i=0;i<=parts;++i) {
                    const auto point=glm::mix(p,q,double(i)/parts);
                    if (glm::distance(point,a.gate())<35.) continue;
                    CHECK_FALSE(a.paved(point,10.));
                }
            }
        }
        for (const auto q:{glm::dvec2(668.,230.),{628.,153.}}) {
            const auto p=a.at(q.x,q.y);
            const auto cell=grid::cellAt(p.x,p.y);
            std::vector<gen::ColliderBox> boxes;
            gen::airfieldBoxes(boxes,plan,cell);
            CHECK(std::any_of(boxes.begin(),boxes.end(),[&](const auto& box) {
                return glm::distance(grid::cellOrigin(cell)+glm::dvec2(box.centre.x,box.centre.z),p)<.01;
            }));
        }
        int white=0,yellow=0,grass=0,farRunway=0,farGrass=0,farApron=0;
        for (glm::dvec2 q:{glm::dvec2(crossU,1520.),{-575.,750.},{750.,175.}}) {
            const auto p=a.at(q.x,q.y);
            const auto cell=grid::cellAt(p.x,p.y);
            std::vector<Vertex> mesh;
            gen::addAirfields(mesh,plan,cell,0);
            mesh_checks::checkValid(mesh,.99f);
            for (const auto& v:mesh) {
                if (v.material==std::uint32_t(Material::TrimPaint)) {
                    white+=v.color.b>.8f;
                    yellow+=v.color.g>.55f && v.color.b<.2f;
                }
                if (v.material!=std::uint32_t(Material::Crop)) continue;
                const auto pos=grid::cellOrigin(cell)+glm::dvec2(v.pos.x,v.pos.z);
                CHECK(a.covers(pos));
                CHECK_FALSE(a.paved(pos));
                ++grass;
            }
            mesh.clear();
            std::vector<Vertex> ground;
            gen::TerrainSurface terrain(ground,gen::terrainQuads(2),grid::kCellSize);
            gen::addTerrain(ground,plan.island(),cell,2,nullptr,&terrain);
            gen::addAirfields(mesh,plan,cell,2,&terrain);
            for (const auto& v:mesh) {
                if (v.material==std::uint32_t(Material::Crop)) ++farGrass;
                if (v.windowId!=gen::kAirfieldPavement) continue;
                if (v.material==std::uint32_t(Material::Asphalt)) {
                    CHECK(v.uv.x>=1169.f);
                    CHECK(v.uv.x<=1431.f);
                    farRunway+=v.uv.x>1300.f;
                }
                if (v.material==std::uint32_t(Material::Concrete) && v.uv.x>4400.f) ++farApron;
            }
        }
        CHECK(farRunway>0);
        CHECK(farGrass>0);
        CHECK(farApron>0);
        CHECK(white>100);
        CHECK(yellow>100);
        CHECK(grass>10);
    }
    CHECK(hubs>=1);
}

TEST_CASE("road survey excludes the whole crossing runway and short clips of a rotated airport pad") {
    town::Airfield field;
    field.length = town::kHubLength;
    field.width = town::kHubWidth;
    field.along = {.6, .8};
    field.side = {-.8, .6};
    field.centre = {1400., -3500.};
    const std::vector<town::Airfield> fields{field};
    town::province::Sketch area{};
    area.airfields.push_back(0);
    terrain::Island land(42);
    const town::province::Survey survey(land, area, fields);
    for (double v : {-1640., -1200., 1200., 1640.}) {
        const auto a = field.at(-900., v), b = field.at(-200., v);
        CHECK_FALSE(survey.dry(a, b, 14., 145.));
        CHECK(town::crossesAirfield(field, b, a, 14.));
    }
    const double end = field.length*.5 + town::kPadEnd;
    const auto p = field.at(end-30., field.padFront()-32.);
    const auto q = field.at(end+30., field.padFront()+28.);
    CHECK_FALSE(town::crossesAirfield(field, p, q, 0.));
    CHECK(town::crossesAirfield(field, p, q, 4.));
    CHECK_FALSE(town::crossesAirfield(field, field.at(-340., -950.), field.at(1800., -950.), 14.));
    CHECK_FALSE(town::crossesAirfield(field, field.accessEnd(), field.at(town::kGateU, field.apronTo()+40.), 16.));
    CHECK(town::crossesAirfield(field, field.accessEnd(), field.gate(), 16.));
}

TEST_CASE("road survey keeps the generated road network off airport pads except for gate access") {
    for (const auto* plan : {&plan42(), &planOf(town::planet(42).front())}) {
        const auto& net = plan->roads();
        REQUIRE_FALSE(plan->airfields().empty());
        int entries = 0, local = 0;
        for (const auto& field : plan->airfields()) {
            INFO("airport at " << field.centre.x << ", " << field.centre.y << " length " << field.length);
            bool connected = false;
            const double reach = field.length*.5+300.;
            const auto view = plan->roadsNear(field.centre-reach, field.centre+reach);
            for (const auto& [road, id] : view.roads) {
                if (id >= net.roads.size()) ++local;
                const auto& path = road->pts;
                if (path.size() < 2) continue;
                const bool gate = glm::distance(path.front(), field.gate()) < .01 ||
                                  glm::distance(path.back(), field.gate()) < .01;
                for (std::size_t k = 1; k < path.size(); ++k) {
                    if (!town::crossesAirfield(field, path[k-1], path[k], road->halfCorridor())) continue;
                    const auto a = field.local(path[k-1]), b = field.local(path[k]);
                    INFO("road " << id << " segment " << k << " from " << a.x << ", " << a.y
                         << " to " << b.x << ", " << b.y << " width " << road->width);
                    const bool access = gate && std::min(a.y,b.y) > field.apronTo()-6.1 &&
                        std::max(std::abs(a.x-town::kGateU),std::abs(b.x-town::kGateU)) < 20.;
                    CHECK(access);
                    connected |= access;
                    ++entries;
                }
            }
            CHECK(connected);
        }
        CHECK(local > 0);
        MESSAGE("Inspected roads around " << plan->airfields().size() << " airports, including "
                << local << " local streets, " << entries << " segments entering a pad");
    }
}

TEST_CASE("road survey keeps the original approach when a bend can skirt an apron corner") {
    town::Airfield field;
    field.centre = {-16376., -50983.};
    const auto gateApproach = field.at(town::kGateU, field.apronTo()+40.);
    const auto start = field.at(-1653., -128.);
    for (bool reverse : {false,true}) {
        std::vector<glm::dvec2> path{start, field.at(-251.,247.), gateApproach};
        if (reverse) std::reverse(path.begin(), path.end());
        REQUIRE(town::crossesAirfield(field, path, 16.));
        town::skirtApronCorner(field, path);
        CHECK_FALSE(town::crossesAirfield(field, path, 16.));
        CHECK(path.front() == (reverse ? gateApproach : start));
        CHECK(path.back() == (reverse ? start : gateApproach));
    }
}

TEST_CASE("a transferred widebody keeps the rear door selected on boarding") {
    const auto& plan=plan42();
    const auto& fields=plan.airfields();
    const auto it=std::find_if(fields.begin(),fields.end(),[](auto& a){return a.widebodyAirport();});
    REQUIRE(it!=fields.end());
    const auto stand=gen::widebodyStand(*it);
    const auto p=stand+it->side*18.-glm::dvec2(-it->side.y,it->side.x)*4.65;
    const glm::dvec3 feet(p.x,it->height,p.y);
    phys::World world;
    Planes old(world,plan),arrived(world,plan);
    old.update(feet,[](auto){return true;});
    REQUIRE(old.enter(feet));
    REQUIRE(old.flown()->craft()==airliner);
    const glm::dvec3 shift(5600.,0.,-2100.);
    arrived.crossOcean(old,shift);
    const auto out=arrived.leave();
    REQUIRE(out);
    CHECK(glm::distance(glm::dvec2(out->x-shift.x,out->z-shift.z),p)<.2);
}
