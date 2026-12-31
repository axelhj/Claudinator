#pragma once

#include "apartment_motion.hpp"
#include "carport_motion.hpp"
#include "gen/garden.hpp"
#include "fences.hpp"

namespace hill_entries {
using namespace gen;

struct Site {
    grid::CellCoord cell;
    Placement b;
    double grade;
};

using Group=std::vector<Site>;

inline void rank(Group& sites,int limit) {
    std::sort(sites.begin(),sites.end(),[](const auto& a,const auto& b) {
        return a.grade!=b.grade ? a.grade>b.grade : a.b.seed<b.b.seed;
    });
    if (sites.size()>std::size_t(limit)) sites.resize(limit);
}

inline void approach(phys::World& world,const town::Plan& plan,const Site& site) {
    const auto& b=site.b;
    auto scene=cellColliders(plan,site.cell);
    const auto i=std::find_if(scene.buildings.begin(),scene.buildings.end(),[&](const auto& q){
        return q.seed==b.seed;
    });
    REQUIRE(i!=scene.buildings.end());
    std::vector<std::vector<JPH::BodyID>> bodies;
    world.addStatic(scene,&bodies);
    phys::Fences fences(world);
    fences.add(scene.cell,scene.panels,scene.hedges);
    world.remove(bodies[std::size_t(i-scene.buildings.begin())]);
    const auto p=interiorPlan(b,grid::cellOrigin(site.cell));
    REQUIRE(p);
    std::set<std::uint64_t> loaded{grid::key(site.cell)};
    p->entrances([&](auto door,auto) {
        for (float z:{door.z,b.walk.gate.y}) {
            const auto v=p->world({door.x,door.y,z});
            const auto cell=grid::cellAt(v.x,v.z);
            if (!loaded.insert(grid::key(cell)).second) continue;
            const auto other=cellColliders(plan,cell);
            world.addStatic(other);
            fences.add(cell,other.panels,other.hedges);
        }
    });
    apartments_test::Traverse actor(world,*p);
    actor.furnish(0);
    p->entrances([&](auto door,auto) {
        CAPTURE(door.x); CAPTURE(door.y); CAPTURE(door.z); CAPTURE(b.walk.gate.y);
        CAPTURE(b.entry.count); CAPTURE(b.entry.rise); CAPTURE(b.entry.start.x);
        CAPTURE(b.entry.start.y); CAPTURE(b.entry.start.z);
        CHECK(actor.enter(door,b,true));
    });
}

inline bool drive(const town::Plan& plan,const Site& site) {
    const auto scene=cellColliders(plan,site.cell);
    const auto& b=site.b;
    const auto car=std::find_if(scene.cars.begin(),scene.cars.end(),[&](const auto& v) {
        return b.drive.covers(glm::vec2(v.pos.x,v.pos.z)-b.centre,0.f);
    });
    if (car==scene.cars.end()) return false;
    const auto origin=grid::cellOrigin(site.cell);
    const auto gate=origin+glm::dvec2(b.centre+b.drive.at(1.f));
    phys::World world;
    world.addStatic(scene);
    phys::Fences fences(world);
    fences.add(scene.cell,scene.panels,scene.hedges);
    const auto lo=grid::cellAt(gate.x-10.,gate.y-10.),hi=grid::cellAt(gate.x+10.,gate.y+10.);
    for (int z=lo.z;z<=hi.z;++z) for (int x=lo.x;x<=hi.x;++x) {
        const grid::CellCoord c{x,z};
        if (c==site.cell) continue;
        const auto other=cellColliders(plan,c);
        world.addStatic(other);
        fences.add(c,other.panels,other.hedges);
    }
    // Mount the actual parked vehicle, preserving the pitch and roll
    // resolved from all four tyre contacts on the sloping apron.
    Cars cars(world);
    cars.addCell(scene);
    const auto at=glm::dvec3(car->pos)+glm::dvec3(origin.x,0.,origin.y);
    REQUIRE(cars.enter(glm::vec3(at),.81f));
    REQUIRE(cars.drivenModel()==car->model);
    auto& vehicle=*cars.driven();
    const auto start=vehicle.precisePosition();
    const auto forward=glm::dvec2(b.drive.front);
    const float sign=glm::dot(forward,glm::dvec2(std::sin(car->yaw),std::cos(car->yaw)))>0. ? 1.f : -1.f;
    const double goal=glm::dot(gate-glm::dvec2(start.x,start.z),forward);
    double progress=0.;
    for (int i=0;i<1300 && progress<goal;++i) {
        const float speed=vehicle.forwardSpeed()*sign;
        vehicle.drive({.throttle=speed<4.f ? .6f*sign : 0.f,.brake=speed>5.f},phys::World::kStep);
        world.step();
        vehicle.afterStep();
        const auto d=vehicle.precisePosition()-start;
        progress=glm::dot(glm::dvec2(d.x,d.z),forward);
    }
    CAPTURE(goal); CAPTURE(progress); CAPTURE(sign);
    CHECK(progress>=goal);
    CHECK(vehicle.body(1.f)[1].y>.85f);
    return true;
}

inline void survey(const town::Plan& plan,int limit) {
    Group police,housing,business,villa,fronts;
    std::vector<std::pair<double,std::uint64_t>> sites;
    const auto& land=plan.island();
    const auto grade=[&](glm::dvec2 p){return town::slopeAt(land,p);};
    for (const auto& office:plan.precincts()) if (office.headquarters) {
        for (const auto& b:planCell(plan,office.cell()))
            if (b.seed==office.seed) police.push_back({office.cell(),b,grade(office.centre)});
    }
    for (const auto& [key,tile]:plan.metro().districts()) {
        using D=town::District;
        if (tile.use!=D::InnerResidential && tile.use!=D::Suburb && tile.use!=D::Commercial &&
            tile.use!=D::Downtown && tile.use!=D::Midtown && tile.use!=D::Upscale) continue;
        const auto p=town::layoutCentre(tile.cell);
        if (!plan.bounds().contains(grid::cellAt(p.x,p.y)) || glm::distance(p,plan.startCentre())>25000.) continue;
        sites.emplace_back(-grade(p),key);
    }
    std::sort(sites.begin(),sites.end());
    int seen=0;
    for (const auto& [s,key]:sites) {
        (void)s;
        if (++seen>18) break;
        const auto tile=plan.metro().districts().at(key).cell;
        constexpr int span=town::kCellsPerLayoutSide;
        for (int j=1;j<span-1;++j) for (int i=1;i<span-1;++i) {
            const grid::CellCoord cell{tile.x*span+i,tile.y*span+j};
            const auto origin=grid::cellOrigin(cell);
            for (const auto& b:planCell(plan,cell)) {
                if (b.facility!=Facility::None) continue;
                const auto point=origin+glm::dvec2(b.centre);
                const auto slope=grade(point);
                if (b.carport!=Carport::None) (b.apartments ? housing : business).push_back({cell,b,slope});
                if (b.garage && b.drive.width>0.f && b.type==BuildingType::Villa) villa.push_back({cell,b,slope});
                if (garden::plan(b) && interiorPlan(b,origin)) fronts.push_back({cell,b,slope});
            }
        }
        const int goal=limit*3;
        if (int(housing.size())>=goal && int(business.size())>=goal && int(villa.size())>=goal &&
            int(fronts.size())>=goal && seen>=5) break;
    }
    ports_test::Counts count;
    int houses=0;
    double garage=0.;
    for (auto* g:{&police,&housing,&business,&fronts,&villa}) {
        rank(*g,limit*(g==&villa ? 5 : 1));
        for (const auto& site:*g) {
            CAPTURE(site.cell.x); CAPTURE(site.cell.z); CAPTURE(site.b.seed); CAPTURE(site.grade);
            if (g==&fronts) {
                phys::World world;
                approach(world,plan,site);
            } else if (g==&villa) {
                if (drive(plan,site)) {
                    garage=std::max(garage,site.grade*100.);
                    if (++houses>=limit) break;
                }
            } else ports_test::exercise(plan,site.cell,site.b,count);
        }
    }
    const auto steep=[](const Group& group) { return group.empty() ? 0. : group.front().grade*100.; };
    MESSAGE("Hillside Jolt runs, police ",count.police," at up to ",steep(police),
            "%, apartments ",count.housing," at ",steep(housing),"%, offices ",count.commercial,
            " at ",steep(business),"%, houses ",houses," at ",garage,"%, planted entries ",
            fronts.size()," at ",steep(fronts),"%");
    CHECK(count.total()>0);
    if (land.jungle()) CHECK(houses>0); // shop houses instead of apartment blocks
    else CHECK_FALSE(fronts.empty());
}

} // namespace hill_entries

TEST_CASE("sloped entrances: a hatchback clears the uphill desert precinct driveway from the sidewalk"
          * doctest::test_suite("full")) {
    const auto frame=town::province::startingArea(town::planet(42)[town::kDesertRegion]);
    const town::Plan plan(frame);
    constexpr grid::CellCoord cell{-8585,27045};
    const auto buildings=gen::planCell(plan,cell);
    const auto it=std::find_if(buildings.begin(),buildings.end(),[](const auto& b) {
        return b.seed==11458843701600143937ULL;
    });
    REQUIRE(it!=buildings.end());
    REQUIRE(it->facility==gen::Facility::Headquarters);
    ports_test::Counts count;
    ports_test::exercise(plan,cell,*it,count);
    CHECK(count.police==1);

    // At this bend the right-hand stall faces a sidewalk a metre farther
    // from the plot than the lobby does. Both wheels need continuous support.
    const gen::carport::Lane lane(*it);
    phys::World world;
    const auto origin=grid::cellOrigin(cell);
    for (int j=-1;j<=1;++j) for (int i=-1;i<=1;++i)
        world.addStatic(gen::cellColliders(plan,{cell.x+i,cell.z+j}));
    for (const float x:{-1.f,0.f,1.f}) {
        auto last=double(lane.base+lane.parkingFloor());
        for (int i=0;i<=66;++i) {
            const auto v=lane.at(x,0,-.1f*i);
            const auto p=origin+glm::dvec2(v.x,v.z);
            const auto h=world.groundBelow(p.x,p.y,v.y+1.5,v.y-1.6);
            CAPTURE(x); CAPTURE(i); CAPTURE(h); CAPTURE(last);
            CHECK(std::abs(h-last)<.095);
            last=h;
        }
    }
}

TEST_CASE("sloped entrances: Jolt traverses planted fronts and drives on the hilliest streamed sites"
          * doctest::test_suite("benchmark")) {
    const auto* trial=std::getenv("TOWN_HILL_ENTRIES");
    const int limit=trial ? std::clamp(std::atoi(trial),1,32) : 3;
    for (unsigned id:{0u,1u,7u,8u}) {
        CAPTURE(id);
        const auto frame=town::province::startingArea(town::planet(42)[id]);
        const town::Plan plan(frame);
        hill_entries::survey(plan,limit);
        if (!trial || limit==1) break;
    }
}
