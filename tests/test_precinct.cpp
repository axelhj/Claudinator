#include "gen/cell.hpp"
#include "apartment_motion.hpp"
#include "gen/police_station.hpp"
#include "precinct_flight.hpp"
#include "patrol_pads.hpp"
#include "province_survey.hpp"
#include "shared_plan.hpp"
#include "mesh_checks.hpp"

#include <doctest.h>
#include <set>
#include <cstdlib>

namespace {

void checkDistricts(const town::Plan& plan) {
    int offices=0,large=0,basements=0,small=0,towns=0;
    for (const auto& town:plan.towns()) {
        if (town.village) continue;
        if (!town.city && town.population<60000) {
            ++towns;
            if (std::any_of(plan.precincts().begin(),plan.precincts().end(),[&](const auto& s) {
                return !s.headquarters && glm::distance(s.centre,town.centre)<1800.;
            })) ++small;
        }
    }
    for (const auto& city:plan.metro().metros()) {
        if (city.population<60000) continue;
        CAPTURE(city.town); CAPTURE(city.population);
        const auto count=std::count_if(plan.precincts().begin(),plan.precincts().end(),[&](const auto& s) {
            return s.headquarters && std::any_of(city.centres.begin(),city.centres.end(),[&](auto centre) {
                return glm::distance(s.centre,centre)<1800.;
            });
        });
        CHECK(count==1);
    }
    std::set<std::uint64_t> seeds;
    for (const auto& site:plan.precincts()) {
        CAPTURE(site.seed);
        CHECK(seeds.insert(site.seed).second);
        large+=site.headquarters;
        offices+=!site.headquarters;
        basements+=site.underground;
        CHECK(glm::distance(site.door(),site.garage())>6.f);
        if (!site.headquarters) continue;
        CHECK(glm::distance(site.pad(0),site.pad(1))>2.*gen::kRotorRadius+1.);
        CHECK(site.pad(0).y>site.base+16.);
    }
    MESSAGE("precincts "<<large<<" HQ, "<<offices<<" offices, "<<basements<<" basements, "
            <<small<<" / "<<towns<<" towns with a neighbourhood station");
    CHECK(large>0);
    CHECK(small*2>towns);
}

void checkOffices(const town::Plan& plan,int limit) {
    std::vector<std::pair<double,std::uint64_t>> sites;
    for (const auto& [key,tile]:plan.metro().districts()) {
        using D=town::District;
        if (tile.use!=D::InnerResidential && tile.use!=D::Downtown && tile.use!=D::Midtown) continue;
        sites.emplace_back(glm::distance(town::layoutCentre(tile.cell),plan.startCentre()),key);
    }
    std::sort(sites.begin(),sites.end());
    int total=0,local=0,fixed=0;
    std::set<std::uint64_t> seen;
    for (const auto& item:sites) {
        const auto coord=plan.metro().districts().at(item.second).cell;
        const auto tile=plan.layout(coord);
        if (!tile || tile->plots.empty()) continue;
        CAPTURE(coord.x); CAPTURE(coord.y);
        ++total;
        int stations=0,localOffices=0;
        constexpr int side=town::kCellsPerLayoutSide;
        for (int x=0;x<side;++x) for (int z=0;z<side;++z) {
            const grid::CellCoord cell{coord.x*side+x,coord.y*side+z};
            const auto offices=town::precinctsIn(plan,cell,tile.get());
            for (const auto& station:offices) {
                CAPTURE(station.seed);
                ++stations;
                const bool reserved=std::any_of(plan.precincts().begin(),plan.precincts().end(),[&](const auto& other) {
                    return station.seed==other.seed;
                });
                localOffices+=!reserved;
                CHECK(seen.insert(station.seed).second);
                CHECK((reserved || !station.headquarters));
                CHECK(town::layoutAt(station.centre)==coord);
                if (station.headquarters) ++fixed;
                else ++local;
                const auto buildings=gen::planCell(plan,cell);
                const auto actual=std::count_if(buildings.begin(),buildings.end(),[&](const auto& b) {
                    return b.seed==station.seed && gen::policeFacility(b.facility);
                });
                CHECK(actual==1);
            }
        }
        // A 2 km layout cell may contain the centres of two separate
        // towns. A district office must not duplicate a reserved station.
        CHECK((stations<=1 || localOffices==0));
        if (total>=limit) break;
    }
    MESSAGE("districts sampled "<<total<<" local offices "<<local<<" headquarters "<<fixed);
    if (total>=25) CHECK((local+fixed)*2>total);
}

}

TEST_CASE("police coverage follows city centres and smaller market towns") {
    checkDistricts(plan42());
    const town::Plan streamed(town::province::startingWindow(town::planet(42)[0]));
    checkDistricts(streamed);
    checkOffices(plan42(),4);
    if (const auto* n=std::getenv("TOWN_PRECINCT_STRESS")) {
        const auto count=std::clamp(std::atoi(n),12,100);
        checkOffices(plan42(),count);
        for (const auto seed:{42,7,29032,86119}) for (unsigned region:{0u,1u}) {
            CAPTURE(seed); CAPTURE(region);
            const town::Plan plan(town::province::startingWindow(town::planet(seed)[region]));
            checkDistricts(plan);
            checkOffices(plan,count);
        }
    }
}

TEST_CASE("police stations reserve their lot, a public entrance and unobstructed roof pads") {
    const auto& plan=plan42();
    int large=0,small=0;
    for (const auto& site:plan.precincts()) {
        if ((site.headquarters ? large : small)>=4) continue;
        CAPTURE(site.seed);
        const auto buildings=gen::planCell(plan,site.cell());
        const auto it=std::find_if(buildings.begin(),buildings.end(),[&](auto& b){return b.seed==site.seed;});
        REQUIRE(it!=buildings.end());
        const auto& b=*it;
        REQUIRE(gen::policeFacility(b.facility));
        REQUIRE(b.garage);
        CHECK((b.carport==gen::Carport::Underground)==site.underground);
        CHECK(b.drive.width>=2.f);
        CHECK(b.drive.gate.y>b.drive.start.y);
        const auto p=gen::interiorPlan(b,grid::cellOrigin(site.cell()));
        REQUIRE(p);
        REQUIRE(p->stairs);
        CHECK(glm::distance(p->world(p->door),site.door())<.01);
        CHECK(p->floors.size()==std::size_t(site.floors()));
        for (int i=0;i<site.floors();++i) {
            const auto rooms=gen::interiorLayout(*p,i);
            CHECK_FALSE(rooms.rooms.empty());
            CHECK_FALSE(rooms.parts.empty());
        }
        const auto boxes=gen::buildingBoxes(b);
        REQUIRE_FALSE(boxes.empty());
        const auto model=b.model();
        std::size_t last=0;
        for (int lod:{0,1,2}) {
            std::vector<Vertex> vertices;
            MeshBuilder mesh(vertices);
            gen::generateBuilding(mesh,model,lod);
            mesh_checks::checkValid(vertices,.7f);
            if (last) CHECK(vertices.size()<last);
            last=vertices.size();
            if (!site.headquarters) continue;
            const auto tallest=std::max_element(vertices.begin(),vertices.end(),[](auto& a,auto& b) {
                return a.pos.y<b.pos.y;
            });
            REQUIRE(tallest->pos.y>152.f);
            for (int i:{0,1}) {
                const auto pad=p->local(site.pad(i));
                CHECK(std::any_of(vertices.begin(),vertices.end(),[&](const auto& v) {
                    const auto d=v.pos-pad;
                    return std::abs(d.y)<.004f && std::abs(std::hypot(d.x,d.z)-5.21f)<.004f;
                }));
                CHECK(std::none_of(vertices.begin(),vertices.end(),[&](const auto& v) {
                    const auto d=v.pos-pad;
                    return d.y>.12f && std::hypot(d.x,d.z)<5.05f;
                }));
            }
        }
        if (!site.headquarters) { ++small; continue; }
        ++large;
        REQUIRE(p->shaft);
        CHECK(p->roofParapet>0);
        std::vector<AircraftDraw> parked;
        town::parkedPatrols(plan,site.pad(0),parked,[&](const auto& s,int) { return s.seed==site.seed; });
        REQUIRE(parked.size()==2);
        for (int i:{0,1}) {
            CHECK(parked[i].craft==gen::Craft::PoliceHeli);
            CHECK(parked[i].origin==site.pad(i));
        }
        parked.clear();
        town::parkedPatrols(plan,site.pad(0),parked,[&](const auto& s,int i){return s.seed==site.seed && i==1;});
        REQUIRE(parked.size()==1);
        CHECK(parked.front().origin==site.pad(1));
    }
    CHECK(large>0);
    CHECK(small>0);
}

TEST_CASE("station chopper colliders leave each pad independently and return after patrol") {
    const auto& plan=plan42();
    const auto hq=std::find_if(plan.precincts().begin(),plan.precincts().end(),[](const auto& s) {
        return s.headquarters;
    });
    REQUIRE(hq!=plan.precincts().end());
    town::PatrolPads pads;
    pads.bind(plan,gen::planCell(plan,hq->cell()));
    REQUIRE(pads.site==&*hq);
    phys::World world;
    for (int mask:{3,2,2,0,1,3}) {
        pads.update(world,[&](const auto&,int pad){return mask&(1<<pad);});
        world.step();
        for (int i=0;i<2;++i) {
            const bool parked=mask&(1<<i);
            CHECK(!pads.bodies[i].empty()==parked);
            for (auto id:pads.bodies[i]) CHECK(pads.index(id)==i);
            const auto pad=hq->pad(i);
            const auto top=world.groundBelow(pad.x,pad.z,pad.y+3,pad.y);
            CHECK((top>pad.y+2)==parked);
        }
    }
    pads.clear(world);
    world.step();
    for (int i=0;i<2;++i) {
        const auto pad=hq->pad(i);
        CHECK(world.groundBelow(pad.x,pad.z,pad.y+3,pad.y)<pad.y+.01);
    }
}

TEST_CASE("public precinct doors lead through the staffed building to both rooftop pads" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    int visited=0;
    const auto* stress=std::getenv("TOWN_PRECINCT_STRESS");
    const int limit=stress ? std::clamp(std::atoi(stress),2,64) : 2;
    for (const auto& site:plan.precincts()) {
        if (!site.headquarters) continue;
        CAPTURE(site.seed); CAPTURE(visited);
        const auto c=site.cell();
        const auto scene=gen::cellColliders(plan,c);
        phys::World world;
        std::vector<std::vector<JPH::BodyID>> bodies;
        world.addStatic(scene,&bodies);
        town::PatrolPads pads;
        pads.bind(plan,scene.buildings);
        pads.update(world,[](const auto&,int){return true;});
        const auto it=std::find_if(scene.buildings.begin(),scene.buildings.end(),[&](const auto& b) {
            return b.seed==site.seed;
        });
        REQUIRE(it!=scene.buildings.end());
        const auto p=gen::interiorPlan(*it,grid::cellOrigin(c));
        REQUIRE(p);
        REQUIRE(p->shaft);
        REQUIRE(p->stairs);
        REQUIRE(p->roofParapet>0);
        const auto frontage=site.door()+glm::dvec3(site.front.x,0,site.front.y)*2.21;
        const auto other=grid::cellAt(frontage.x,frontage.z);
        if (other!=c) world.addStatic(gen::cellColliders(plan,other));
        for (auto id:bodies[it-scene.buildings.begin()]) world.bodies().RemoveBody(id);
        apartments_test::Traverse trip(world,*p);
        trip.furnish(0);
        REQUIRE(trip.enter(p->door,*it));
        const auto x=p->stairs->max.x+1.12f;
        const auto z=p->stairs->min.y-.96f;
        const auto lift=p->liftAt(0);
        REQUIRE(trip.stand({0,lift.z}));
        REQUIRE(trip.stand({x,lift.z}));
        REQUIRE(trip.stand({x,z}));
        for (int i=0;i<int(p->floors.size());++i) {
            CAPTURE(i);
            REQUIRE(trip.flight(true));
            CHECK(std::abs(trip.local().y-p->floors[i].top)<.11f);
        }
        REQUIRE(trip.stand({x,z}));
        // Pass in front of the mast, behind the tail rotors even on
        // the smallest deck, then walk between the two helicopters.
        const float passage=p->floors.back().bounds.min.y+4.59f;
        REQUIRE(trip.stand({x,passage}));
        REQUIRE(trip.stand({0,passage}));
        REQUIRE(trip.stand({0,p->floors.back().bounds.max.y-5.8f}));
        REQUIRE(trip.stand({0,passage}));
        REQUIRE(trip.stand({x,passage}));
        REQUIRE(trip.stand({x,z}));
        for (int i=int(p->floors.size())-1;i>=0;--i) {
            CAPTURE(i);
            REQUIRE(trip.flight(false));
            CHECK(trip.people.level()==i);
        }
        REQUIRE(trip.stand({x,z}));
        REQUIRE(trip.stand({x,lift.z}));
        REQUIRE(trip.stand({0,lift.z}));
        REQUIRE(trip.stand({0,p->door.z+.85f}));
        pads.clear(world);
        if (++visited>=limit) break;
    }
    CHECK(visited>=2);
    MESSAGE("Walked to the rooftop and back at "<<visited<<" headquarters");
}
