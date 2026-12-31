#include "abandoned.hpp"
#include "gen/airfield.hpp"
#include "gen/derelict.hpp"
#include "gen/derelict_hangar.hpp"
#include "gen/grass.hpp"
#include "mesh_checks.hpp"
#include "physics.hpp"
#include "province_survey.hpp"
#include "shared_plan.hpp"
#include "road_surface.hpp"

#include <doctest.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <future>
#include <unordered_set>

namespace {
using Field=town::abandoned::Field;
using Point=glm::dvec2;

void inspectFields(const town::Plan& plan) {
    const auto fields=town::abandoned::sites(plan);
    REQUIRE(!fields.empty());
    std::unordered_set<std::uint64_t> sectors;
    for (const auto& a:fields) {
        const auto p=a.stand();
        const auto sector=town::province::cell(a.centre);
        CAPTURE(a.centre.x); CAPTURE(a.centre.y);
        if (std::getenv("TOWN_STRIP_SURVEY"))
            std::printf("Abandoned strip %.3f %.3f, stand %.3f %.3f %.3f, yaw %.4f\n",
                        a.centre.x,a.centre.y,p.x,p.y,p.z,a.yaw());
        CHECK(sectors.insert(grid::pack(sector.x,sector.y)).second);
        const double halo=plan.frame().streaming ? 1590. : 840.;
        CHECK(plan.roadsNear(a.centre-halo,a.centre+halo).roads.empty());
        CHECK(plan.tracksIn(a.centre-halo,a.centre+halo).empty());
        CHECK(plan.onRunway(a.hangar()));
        CHECK(town::pavedForDriving(plan,a.stand()));
        CHECK(town::pavedForDriving(plan,{a.centre.x,a.height,a.centre.y}));
        CHECK_FALSE(plan.onRunway(a.at(0.,13.)));
        CHECK(glm::length(Point(std::sin(a.yaw()),std::cos(a.yaw()))-a.along)<.001);
        CHECK(glm::distance(a.hangar(),Point(p.x,p.z))<.001);
        for (const auto& field:plan.airfields()) CHECK_FALSE(field.covers(a.centre,3600.));
        for (double u=-275.;u<245.;u+=5.) for (double v:{-15.,0.,15.}) {
            const auto q=a.at(u,v);
            CHECK(plan.island().ground(q)==a.height);
            CHECK(plan.onAirfield(q));
            CHECK_FALSE(plan.waterReserved(q,10.));
            CHECK_FALSE(plan.island().quarryReserved(q,70.));
            CHECK_FALSE(plan.nearRail(q,12.));
        }
    }
}

void exercise(const town::Plan& plan,const Field& a) {
    const auto pos=[&](double u,double v,double h) {
        const auto p=a.at(u,v);
        return glm::dvec3(p.x,a.stand().y+h,p.y);
    };
    phys::World world;
    std::unordered_set<std::uint64_t> cells;
    double area=0.;
    const auto hangar=a.hangar();
    const auto owner=grid::cellAt(hangar.x,hangar.y);
    for (double u=-280.;u<=252.;u+=4.) for (double v:{-20.,0.,20.}) {
        const auto p=a.at(u,v);
        const auto cell=grid::cellAt(p.x,p.y);
        if (!cells.insert(grid::key(cell)).second) continue;
        world.addStatic(gen::cellColliders(plan,cell));
        std::vector<gen::Plant> plants;
        gen::addGrass(plants,plan,cell,{},{});
        const auto origin=grid::cellOrigin(cell);
        const auto weeds=std::count_if(plants.begin(),plants.end(),[&](const auto& g) {
            return a.paved(origin+Point(g.pos.x,g.pos.z));
        });
        CHECK(weeds==0);
        std::size_t count=0;
        for (int lod=0;lod<3;++lod) {
            std::vector<Vertex> mesh;
            gen::derelict::mesh(mesh,plan,cell,lod,nullptr);
            if (!mesh.empty()) mesh_checks::checkValid(mesh);
            if (cell==owner) {
                CAPTURE(lod); CAPTURE(mesh.size());
                CHECK(std::any_of(mesh.begin(),mesh.end(),[](auto& v){
                    return v.material==std::uint32_t(Material::CorrugatedSteel);
                }));
                if (lod>0) CHECK(mesh.size()<count);
                count=mesh.size();
            }
            if (!lod) mesh_checks::forEachTriangle(mesh,[&](const Vertex& x,const Vertex& y,const Vertex& z) {
                if (x.windowId!=gen::kAirfieldPavement || std::abs(x.pos.y-a.stand().y)>.002) return;
                CHECK(x.normal.y>.99f);
                area+=.5*glm::length(glm::cross(y.pos-x.pos,z.pos-x.pos));
            });
        }
    }
    const double apron=38.*36.;
    CHECK(std::abs(area-Field::length*Field::width-apron)<.1);
    // Gear-height casts cover all joints, including cells bisected by the runway.
    double variation=0.;
    for (double u=Field::bay;u<239.;u+=.25) for (double v:{-5.,0.,5.}) {
        const auto p=pos(u,v,0.);
        const auto floor=world.groundBelow(p.x,p.z,p.y+1.,p.y-1.);
        variation=std::max(variation,std::abs(floor-p.y));
    }
    CHECK(variation<.01);
    const auto clear=[&](double x,double y,double z,float length) {
        return world.sphereCast(pos(x,z,y),{a.along.x,0.f,a.along.y},length,.31f);
    };
    for (double v:{-14.,-12.,0.,12.,14.})
        for (double h:{1.23,3.8,5.51,7.88}) CHECK(clear(Field::bay-11.,h,v,523.f)>522.f);
    CHECK(clear(Field::bay-23.,1.4,gen::derelict::hatch,18.f)>17.f);
    CHECK(clear(Field::bay-23.,1.4,0.,18.f)<9.f);
    CHECK(clear(Field::bay,4.,17.25,28.f)<18.f);
    CHECK(clear(Field::bay,4.,-17.25,28.f)<18.f);
    const auto roof=world.groundBelow(hangar.x,hangar.y,a.height+26.,a.height+6.);
    CHECK(roof>a.height+13.);
}
} // namespace

TEST_CASE("abandoned: isolated runway with a weathered timber hangar and a clear taxi path") {
    const auto& plan=plan42();
    inspectFields(plan);
    REQUIRE(town::abandoned::sites(plan).size()==1);
    exercise(plan,town::abandoned::sites(plan).front());
}

TEST_CASE("abandoned: loading a wider window preserves the dormant strip" * doctest::test_suite("full")) {
    using namespace town::province;
    const auto frame=startingWindow(town::planet(42)[0]);
    const auto narrow=around(frame,centre(frame.province));
    const town::Plan first(narrow);
    inspectFields(first);
    const auto a=town::abandoned::sites(first);
    REQUIRE(a.size()==1);
    exercise(first,a.front());
    const town::Plan full(frame);
    inspectFields(full);
    const auto all=town::abandoned::sites(full);
    const auto same=std::find_if(all.begin(),all.end(),[&](const auto& b){ return b.centre==a.front().centre; });
    REQUIRE(same!=all.end());
    CHECK(same->stand()==a.front().stand());
    CHECK(same->yaw()==a.front().yaw());
    CHECK(all.size()<9);
    // Small ponds are fitted lazily per worker. Grading the runway must
    // never turn a previously rejected hillside pond into a new hazard.
    const bool clear=std::async(std::launch::async,[&] {
        for (const auto& field:all)
            for (double u=-280.;u<=300.;u+=4.) for (double v=-24.;v<=24.;v+=4.) {
                const auto p=field.at(u,v);
                if (full.waterReserved(p,12.) || full.island().ground(p)!=field.height) return false;
            }
        return true;
    }).get();
    CHECK(clear);
}
