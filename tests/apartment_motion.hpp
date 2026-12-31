#pragma once

#include "apartment_checks.hpp"
#include "gen/apartment_blocks.hpp"
#include "gen/house_access.hpp"
#include "province_survey.hpp"
#include "shared_plan.hpp"
#include "residents.hpp"

#include <array>
#include <cstdlib>
#include <iostream>

namespace apartments_test {

struct Statistics {
    int wings=0,steps=0,stores=0,levels=0,flats=0,rooms=0,roofs=0;
    std::array<int,7> distribution{};
};

// Use the same capsule, gravity, stairs, terrain mesh, and shell swap as
// Play. Include active residents, doors, and stairs in the collision scene.
struct Traverse {
    phys::World& world;
    const InteriorPlan& plan;
    phys::Player actor;
    static const People* occupants() {
        static const People pool(42);
        return &pool;
    }
    Residents people{world,occupants()};
    std::vector<JPH::BodyID> shell;

    Traverse(phys::World& w,const InteriorPlan& p):world(w),plan(p),actor(w,p.origin) {}
    ~Traverse() { world.remove(shell); }

    void furnish(int level) {
        world.remove(shell);
        shell=world.addStatic(interiorCollision(plan,level));
        people.show(plan,level,true);
        world.step();
    }
    glm::vec3 local() const { return plan.local(actor.position()); }
    void step(glm::vec2 dir) {
        const auto m=glm::vec2(plan.front.y,-plan.front.x)*dir.x+plan.front*dir.y;
        // Change the visible floor on the first step crossing its slab,
        // including the downward flight before reaching the landing.
        const auto level=plan.floorAt(local().y);
        if (level!=people.level()) furnish(level);
        people.update(phys::World::kStep,actor.position());
        actor.step({.move=m,.walk=true},phys::World::kStep);
    }
    void settle() {
        for (int i=0;i<34;++i) step({});
    }
    bool stand(glm::vec2 to) {
        for (int i=0;i<1220;++i) {
            const auto v=local();
            const auto d=to-glm::vec2(v.x,v.z);
            if (glm::length(d)<.055f) {
                for (int j=0;j<20;++j) step({});
                const auto at=local();
                if (glm::distance(to,glm::vec2(at.x,at.z))<.142f) return true;
            }
            step(d/std::max(.345f,glm::length(d)));
        }
        const auto p=local();
        MESSAGE("Stopped at "<<p.x<<","<<p.y<<","<<p.z<<" targeting "<<to.x<<","<<to.y);
        return false;
    }

    bool enter(glm::vec3 door,const Placement& b,bool fromGate=false) {
        const auto path=fromGate ? b.walk.gate.y-.18f : std::min(b.walk.gate.y-.25f,door.z+std::max(2.15f,b.entry.count*.3f+.87f));
        const auto start=plan.world({door.x,door.y,path});
        // Like Play::spawn, sample either side of an exact triangle seam.
        // The street may be several metres uphill from a deep front court.
        const auto rise=fromGate ? std::max(1.f,.31f*(path-door.z)+.38f) : 1.f;
        const float top=float(start.y+rise),bottom=float(start.y-std::max(4.f,rise));
        float h=world.groundBelow(start.x,start.z,top,bottom);
        if (h==bottom)
            for (const auto offset:{glm::dvec2(.04,0),{-.04,0},{0,.04},{0,-.04}})
                h=std::max(h,world.groundBelow(start.x+offset.x,start.z+offset.y,top,bottom));
        if (h==bottom) return false;
        actor.teleport({start.x,h+.057,start.z});
        settle();
        bool unlock=false;
        const int steps=fromGate ? std::max(670,int((path-door.z+3.f)*72.f)) : 670;
        for (int i=0;i<steps;++i) {
            const auto p=local();
            if (p.z<door.z-1.f) return unlock;
            const auto d=p-door;
            unlock|=d.z>-.2f && std::abs(d.y)<=.9f && glm::length(glm::vec2(d.x,d.z))<1.65f;
            step({0,-1});
        }
        const auto p=local();
        MESSAGE("Entry stopped at "<<p.x<<","<<p.y<<","<<p.z<<" door "<<door.x<<","<<door.y<<","<<door.z
                <<" path "<<path<<" height "<<h-plan.origin.y);
        return false;
    }

    bool flight(bool climb) {
        const auto& s=*plan.stairs;
        const auto landing=s.min.y-.96f;
        const auto x0=s.min.x+s.size().x*(climb ? .25f : .75f);
        const auto x1=s.min.x+s.size().x*(climb ? .75f : .25f);
        const float z=s.max.y-.626f;
        return stand({x0,landing}) && stand({x0,z}) && stand({x1,z}) && stand({x1,landing});
    }
};

inline void roomsOnFloor(const InteriorPlan& plan,int level,Statistics& n) {
    const auto& f=plan.floors[level];
    const auto layout=interiorLayout(plan,level);
    const apartments::Core core(f.bounds,plan.seed);
    const auto lift=plan.liftAt(level);
    const Route path(core,layout,level ? f.base : plan.door.y);
    const int hall=path.at({lift.x,lift.z});
    REQUIRE(hall>0);
    for (const auto& unit:layout.units) {
        REQUIRE(unit.rooms>=1);
        REQUIRE(unit.rooms<=7);
        ++n.distribution[unit.rooms-1];
        ++n.flats;
        CHECK(path.at(unit.entry)==hall);
    }
    for (const auto& room:layout.rooms) {
        if (!room.unit) continue;
        ++n.rooms;
        CAPTURE(room.unit);
        const auto p=room.bounds.centre();
        CAPTURE(p.x); CAPTURE(p.y);
        CHECK(path.at(p)==hall);
    }
    ++n.levels;
}

inline void exercise(phys::World& world,const Placement& b,grid::CellCoord cell,Statistics& n) {
    const auto p=interiorPlan(b,grid::cellOrigin(cell));
    REQUIRE(p);
    REQUIRE(p->shaft);
    REQUIRE(p->stairs);
    CAPTURE(p->origin.x); CAPTURE(p->origin.z); CAPTURE(p->seed); CAPTURE(b.entry.count);
    Traverse trip(world,*p);
    trip.furnish(0);
    for (auto store:p->shopDoors) {
        CAPTURE(store.at.x);
        CHECK(trip.enter(store.at,b));
        ++n.stores;
    }
    REQUIRE(trip.enter(p->door,b));
    ++n.wings;
    if (b.entry.count) ++n.steps;
    const auto lift=p->liftAt(0);
    REQUIRE(trip.stand({p->door.x,lift.z}));
    REQUIRE(trip.stand({lift.x,lift.z}));
    const auto top=int(p->floors.size())-1;
    for (int i=0;i<=top;++i) {
        CAPTURE(i);
        if (i) {
            REQUIRE(trip.flight(true));
            CHECK(trip.people.level()==i);
        }
        roomsOnFloor(*p,i,n);
        REQUIRE(trip.stand({lift.x,lift.z}));
        CHECK(glm::distance(trip.local(),p->liftAt(i))<.215f);
        CHECK(p->floorAt(trip.local().y)==i);
    }
    if (p->roofParapet>0) {
        ++n.roofs;
        REQUIRE(trip.flight(true));
        CHECK(std::abs(trip.local().y-p->floors.back().top)<.11f);
        const auto middle=p->floors.back().bounds.centre().x;
        REQUIRE(trip.stand({middle,lift.z}));
        REQUIRE(trip.stand({middle,p->floors.back().bounds.max.y-1.23f}));
        REQUIRE(trip.stand({middle,lift.z}));
        REQUIRE(trip.flight(false));
        CHECK(std::abs(trip.local().y-p->floors.back().base)<.11f);
    }
    for (int i=top-1;i>=0;--i) {
        CAPTURE(i);
        REQUIRE(trip.flight(false));
        CHECK(trip.people.level()==i);
        CHECK(p->floorAt(trip.local().y)==i);
    }
    CHECK(trip.stand({p->door.x,lift.z}));
    CHECK(trip.stand({p->door.x,p->door.z+.85f}));
}

inline void terrace(phys::World& world,const Placement& b,grid::CellCoord cell,Statistics& n) {
    const auto p=interiorPlan(b,grid::cellOrigin(cell));
    REQUIRE(p);
    CAPTURE(p->origin.x); CAPTURE(p->origin.z); CAPTURE(p->seed); CAPTURE(b.entry.count);
    Traverse trip(world,*p);
    trip.furnish(0);
    REQUIRE(trip.enter(p->door,b));
    ++n.wings;
    if (b.entry.count) ++n.steps;
    const auto top=int(p->floors.size())-1;
    n.levels+=top+1;
    if (top) {
        REQUIRE(p->stairs);
        REQUIRE_FALSE(p->switchback);
        const auto room=p->floors.front().bounds.inset(.31f);
        const auto corridor=HouseAccess(*p,room,0).x;
        const auto& stair=*p->stairs;
        const auto x=stair.centre().x;
        const auto rise=[&](bool up,int level) {
            CAPTURE(level); CAPTURE(up);
            const auto back=stair.min.y-.655f,front=stair.max.y+.655f;
            const auto from=up==p->reverse ? front : back;
            const auto to=up==p->reverse ? back : front;
            REQUIRE(trip.stand({corridor,from}));
            REQUIRE(trip.stand({x,from}));
            REQUIRE(trip.stand({x,to}));
            CHECK(trip.people.level()==level);
            CHECK(p->floorAt(trip.local().y)==level);
            REQUIRE(trip.stand({corridor,to}));
        };
        REQUIRE(trip.stand({corridor,p->door.z-1.11f}));
        for (int i=1;i<=top;++i) rise(true,i);
        for (int i=top-1;i>=0;--i) rise(false,i);
        CHECK(trip.stand({corridor,p->door.z-1.11f}));
    }
    CHECK(trip.stand({p->door.x,p->door.z+.85f}));
}

inline void visitCell(const town::Plan& plan,grid::CellCoord c,Statistics& n,int target,bool rows) {
    const auto matches=[&](const Placement& b) { return rows ? b.type==BuildingType::RowHouse : b.apartments>0; };
    const auto placements=planCell(plan,c);
    if (std::none_of(placements.begin(),placements.end(),matches)) return;
    auto scene=cellColliders(plan,c);
    phys::World world;
    std::vector<std::vector<JPH::BodyID>> bodies;
    world.addStatic(scene,&bodies);
    std::set<std::uint64_t> loaded{grid::key(c)};
    for (std::size_t i=0;i<scene.buildings.size() && n.wings<target;++i) {
        const auto& b=scene.buildings[i];
        if (!matches(b)) continue;
        const auto p=interiorPlan(b,grid::cellOrigin(c));
        REQUIRE(p);
        p->entrances([&](auto door,auto) {
            for (float z:{door.z,b.walk.gate.y}) {
                const auto at=p->world({door.x,0,z});
                const auto neighbour=grid::cellAt(at.x,at.z);
                if (loaded.insert(grid::key(neighbour)).second) world.addStatic(cellColliders(plan,neighbour));
            }
        });
        for (auto body:bodies[i]) world.bodies().RemoveBody(body);
        if (std::getenv("TOWN_TEST_METRICS"))
            std::cerr<<"building "<<n.wings+1<<" of "<<target<<" seed "<<b.seed<<" cell "<<c.x<<","<<c.z<<std::endl;
        if (rows) terrace(world,b,c,n);
        else exercise(world,b,c,n);
        for (auto body:bodies[i]) world.bodies().AddBody(body,JPH::EActivation::DontActivate);
    }
}

inline Statistics inspect(const town::Plan& plan,int target,bool rows) {
    Statistics n;
    std::vector<std::pair<double,std::uint64_t>> sites;
    const auto other=rows ? town::District::Suburb : town::District::Downtown;
    for (const auto& [key,tile]:plan.metro().districts()) {
        if (tile.use!=town::District::InnerResidential && tile.use!=other) continue;
        const auto centre=plan.metro().metros().at(tile.metro).centre;
        const auto city=plan.frame().streaming ? grid::pack(int(centre.x),int(centre.y)) : std::size_t(tile.metro);
        if (!rows && !apartments::selected(plan.seed(),city)) continue;
        sites.emplace_back(glm::distance(town::layoutCentre(tile.cell),plan.startCentre()),key);
    }
    std::sort(sites.begin(),sites.end());
    if (sites.size()>42) sites.resize(42);
    constexpr int span=town::kCellsPerLayoutSide;
    for (const auto& item:sites) {
        const auto tile=plan.metro().districts().at(item.second).cell;
        for (int z=0;z<span && n.wings<target;++z) for (int x=0;x<span && n.wings<target;++x)
            visitCell(plan,{tile.x*span+x,tile.y*span+z},n,target,rows);
        if (n.wings>=target) break;
    }
    const auto& f=plan.frame();
    if (std::getenv("TOWN_TEST_METRICS")) {
        std::cerr<<"checked "<<n.levels<<" levels, suites by room count";
        for (auto number:n.distribution) std::cerr<<" "<<number;
        std::cerr<<std::endl;
    }
    MESSAGE("seed "<<f.worldSeed<<" region "<<f.id<<" province "<<f.province.x<<","<<f.province.y
            <<" checked "<<n.wings<<" entrances ("<<n.steps<<" stepped), "<<n.stores<<" shop doors, "
            <<n.levels<<" levels, "<<n.flats<<" apartments, "<<n.rooms<<" rooms, "<<n.roofs<<" roofs");
    return n;
}

inline void navigation(bool rows=false) {
    const auto* stress=std::getenv("TOWN_HOUSING_STRESS");
    const int count=stress ? std::clamp(std::atoi(stress),4,100) : rows ? 8 : 2;
    const auto quick=inspect(plan42(),count,rows);
    CHECK(quick.wings==count);
    if (!stress) return;
    for (const auto seed:{42,7,29032}) for (unsigned region:{0u,1u}) {
        CAPTURE(seed); CAPTURE(region);
        const town::Plan plan(town::province::startingWindow(town::planet(seed)[region]));
        CHECK(inspect(plan,count,rows).wings==count);
    }
}
}
