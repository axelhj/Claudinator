#pragma once

#include "apartment_checks.hpp"
#include "gen/apartment_blocks.hpp"
#include "province_survey.hpp"
#include "shared_plan.hpp"
#include "residents.hpp"

#include <cstdlib>
#include <iostream>

namespace apartments_test {

struct Statistics {
    int wings=0,steps=0,stores=0,levels=0,flats=0,rooms=0;
};

// Use the same capsule, gravity, stairs, terrain mesh, and shell swap as
// Play. All bodies are static so the character can sweep independently.
struct Traverse {
    phys::World& world;
    const InteriorPlan& plan;
    phys::Player actor;
    static const People* occupants() {
        static const People pool(42);
        return &pool;
    }
    Residents people{world,occupants()};

    Traverse(phys::World& w,const InteriorPlan& p):world(w),plan(p),actor(w,p.origin) {}
    glm::vec3 local() const { return plan.local(actor.position()); }
    void step(glm::vec2 dir) {
        const auto m=glm::vec2(plan.front.y,-plan.front.x)*dir.x+plan.front*dir.y;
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

    bool enter(glm::vec3 door,float path) {
        const auto start=plan.world({door.x,door.y,path});
        // Like Play::spawn, sample either side of an exact triangle seam.
        const float top=float(start.y+1.),bottom=float(start.y-4.);
        float h=world.groundBelow(start.x,start.z,top,bottom);
        if (h==bottom)
            for (const auto offset:{glm::dvec2(.04,0),{-.04,0},{0,.04},{0,-.04}})
                h=std::max(h,world.groundBelow(start.x+offset.x,start.z+offset.y,top,bottom));
        if (h==bottom) return false;
        actor.teleport({start.x,h+.057,start.z});
        settle();
        bool unlock=false;
        for (int i=0;i<670;++i) {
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
        const auto lift=plan.liftAt(0);
        const auto x0=s.min.x+s.size().x*(climb ? .25f : .75f);
        const auto x1=s.min.x+s.size().x*(climb ? .75f : .25f);
        const float z=s.max.y-.626f;
        return stand({x0,lift.z}) && stand({x0,z}) && stand({x1,z}) && stand({x1,lift.z});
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
    std::vector<JPH::BodyID> shell;
    const auto furnish=[&](int level) {
        world.remove(shell);
        shell=world.addStatic(interiorShell(*p,level).collision);
        trip.people.show(*p,level,true);
        world.step();
    };
    furnish(0);
    const auto approach=[&](glm::vec3 door) {
        return std::min(b.walk.gate.y-.25f,door.z+std::max(2.15f,b.entry.count*.3f+.87f));
    };
    for (auto store:p->shopDoors) {
        CAPTURE(store.at.x);
        CHECK(trip.enter(store.at,approach(store.at)));
        ++n.stores;
    }
    REQUIRE(trip.enter(p->door,approach(p->door)));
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
            furnish(i);
        }
        roomsOnFloor(*p,i,n);
        REQUIRE(trip.stand({lift.x,lift.z}));
        CHECK(glm::distance(trip.local(),p->liftAt(i))<.215f);
        CHECK(p->floorAt(trip.local().y)==i);
    }
    for (int i=top-1;i>=0;--i) {
        CAPTURE(i);
        REQUIRE(trip.flight(false));
        furnish(i);
        CHECK(p->floorAt(trip.local().y)==i);
    }
    CHECK(trip.stand({p->door.x,lift.z}));
    CHECK(trip.stand({p->door.x,p->door.z+.85f}));
    world.remove(shell);
}

inline void visitCell(const town::Plan& plan,grid::CellCoord c,Statistics& n,int target) {
    const auto placements=planCell(plan,c);
    if (std::none_of(placements.begin(),placements.end(),[](auto& p){return p.apartments>0;})) return;
    auto scene=cellColliders(plan,c);
    phys::World world;
    std::vector<std::vector<JPH::BodyID>> bodies;
    world.addStatic(scene,&bodies);
    std::set<std::uint64_t> loaded{grid::key(c)};
    for (std::size_t i=0;i<scene.buildings.size() && n.wings<target;++i) {
        const auto& b=scene.buildings[i];
        if (!b.apartments) continue;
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
        exercise(world,b,c,n);
        for (auto body:bodies[i]) world.bodies().AddBody(body,JPH::EActivation::DontActivate);
    }
}

inline Statistics inspect(const town::Plan& plan,int target) {
    Statistics n;
    std::vector<std::pair<double,std::uint64_t>> sites;
    for (const auto& [key,tile]:plan.metro().districts()) {
        if (tile.use!=town::District::InnerResidential && tile.use!=town::District::Downtown) continue;
        const auto centre=plan.metro().metros().at(tile.metro).centre;
        const auto city=plan.frame().streaming ? grid::pack(int(centre.x),int(centre.y)) : std::size_t(tile.metro);
        if (!apartments::selected(plan.seed(),city)) continue;
        sites.emplace_back(glm::distance(town::layoutCentre(tile.cell),plan.startCentre()),key);
    }
    std::sort(sites.begin(),sites.end());
    if (sites.size()>42) sites.resize(42);
    constexpr int span=town::kCellsPerLayoutSide;
    for (const auto& item:sites) {
        const auto tile=plan.metro().districts().at(item.second).cell;
        for (int z=0;z<span && n.wings<target;++z) for (int x=0;x<span && n.wings<target;++x)
            visitCell(plan,{tile.x*span+x,tile.y*span+z},n,target);
        if (n.wings>=target) break;
    }
    const auto& f=plan.frame();
    if (std::getenv("TOWN_TEST_METRICS")) std::cerr<<"checked "<<n.levels<<" levels"<<std::endl;
    MESSAGE("seed "<<f.worldSeed<<" region "<<f.id<<" province "<<f.province.x<<","<<f.province.y
            <<" checked "<<n.wings<<" entrances ("<<n.steps<<" stepped), "<<n.stores<<" shop doors, "
            <<n.levels<<" levels, "<<n.flats<<" apartments, "<<n.rooms<<" rooms");
    return n;
}

inline void navigation() {
    const auto* stress=std::getenv("TOWN_HOUSING_STRESS");
    const int count=stress ? std::clamp(std::atoi(stress),4,100) : 2;
    const auto quick=inspect(plan42(),count);
    CHECK(quick.wings==count);
    if (!stress) return;
    for (const auto seed:{42,7,29032}) for (unsigned region:{0u,1u}) {
        CAPTURE(seed); CAPTURE(region);
        const town::Plan plan(town::province::startingWindow(town::planet(seed)[region]));
        CHECK(inspect(plan,count).wings==count);
    }
}
}
