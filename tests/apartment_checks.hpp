#pragma once

#include "gen/apartment_layout.hpp"
#include "interior_draw.hpp"
#include "mesh_checks.hpp"
#include "physics.hpp"
#include "player.hpp"

#include <doctest.h>
#include <set>

namespace apartments_test {

using namespace gen;

inline Placement block(std::uint64_t seed,glm::vec2 size,StreetLevel street) {
    Placement b;
    b.seed=seed;
    b.type=BuildingType::Loft;
    b.lot={-.5f*size,.5f*size};
    b.apartments=6;
    b.street=street;
    b.footprint=footprintOf(b.model());
    b.base=32.f;
    b.footing=31.f;
    b.forward=glm::normalize(glm::vec2(.73f,-.41f));
    return b;
}

inline void sectioning() {
    std::set<int> roomCounts;
    int homes=0,large=0,along=0;
    for (int seed=0;seed<256;++seed) {
        const auto choice=rng::hash(seed,0xAFE);
        const glm::vec2 size(9.26f+(choice%250)*.1f,8.56f+(choice/250%163)*.1f);
        const Footprint bounds{{-size.x*.5f,6.f-size.y},{size.x*.5f,6.f}};
        const auto street=apartments::streetUse(bounds,seed,true);
        const apartments::Core core(bounds,seed);
        CAPTURE(seed); CAPTURE(size.x); CAPTURE(size.y);
        CHECK(core.stairs.size().y>3.74f);
        CHECK(core.stairs.min.y-core.lift.max.y>1.8f);
        CHECK(core.stairs.max.y<core.shell.max.y);
        CHECK(core.stairs.max.x<core.shell.max.x-.1f);
        CHECK(core.stairs.min.x>core.shell.min.x+.1f);
        std::vector<std::pair<float,int>> previous;
        for (int i=0;i<6;++i) {
            CAPTURE(i);
            apartments::Floor floor(bounds,seed,i,street);
            std::vector<std::pair<float,int>> current;
            int shops=0;
            for (const auto& s:floor.spaces) {
                shops+=s.use==apartments::Use::Shop;
                if (s.use!=apartments::Use::Apartment) continue;
                CAPTURE(s.rooms); CAPTURE(s.entry);
                ++homes;
                if (s.rooms>=5) ++large;
                if (s.longitudinal) {
                    ++along;
                    CHECK(s.rooms>=4);
                    CHECK(s.bounds.size().y>s.bounds.size().x);
                }
                roomCounts.insert(s.rooms);
                current.emplace_back(s.entry,s.rooms);
                const apartments::Rooms cut(s,rng::hash(seed,i));
                CHECK(int(cut.rooms.size())==s.rooms);
                CHECK(s.bounds.size().x>=3.3f);
                CHECK(s.bounds.size().y>=3.82f);
                const auto& living=cut.rooms.front().bounds;
                CHECK(s.inner()>=living.min.x-.01f);
                CHECK(s.inner()<=living.max.x+.01f);
                CHECK(s.entry>living.min.y+.71f);
                CHECK(s.entry<living.max.y-.71f);
                for (std::size_t j=0;j<cut.rooms.size();++j) {
                    const auto& room=cut.rooms[j];
                    CHECK(room.bounds.size().x>=2.62f);
                    CHECK(room.bounds.size().y>=2.62f);
                    CHECK_FALSE(cut.passages(room,s.door()).empty());
                    for (std::size_t k=0;k<j;++k)
                        CHECK_FALSE(apartments::Rooms::intersects(room.bounds,cut.rooms[k].bounds));
                }
            }
            if (i || street!=StreetLevel::Shops) CHECK_FALSE(current.empty());
            if (i) CHECK(current!=previous);
            previous=std::move(current);
            CHECK(shops==(i || street==StreetLevel::Housing ? 0 : street==StreetLevel::Shops ? 2 : 1));
        }
    }
    MESSAGE(homes<<" apartments, "<<large<<" family apartments, "<<along<<" along the facade");
    CHECK(along>80);
    CHECK(large>600);
    CHECK(roomCounts.size()==7);
}

// Flood a walkable grid after expanding every solid by the player's
// capsule radius. A visible doorway does not imply it can be traversed.
struct Route {
    static constexpr float step=.127f;
    Footprint bounds;
    int width,depth;
    std::vector<int> labels;

    Route(const apartments::Core& core,const InteriorLayout& layout,float base)
        : bounds(core.shell),width(int(bounds.size().x/step)),depth(int(bounds.size().y/step)),
          labels(std::size_t(width*depth)) {
        const auto obstacle=[&](Footprint b) {
            b=b.inset(-phys::Player::kRadius);
            const auto lo=grid(b.min),hi=grid(b.max);
            for (int z=lo.y;z<=hi.y;++z) for (int x=lo.x;x<=hi.x;++x) {
                const auto q=bounds.min+glm::vec2(x+.5f,z+.5f)*step;
                if (q.x>=b.min.x && q.x<=b.max.x && q.y>=b.min.y && q.y<=b.max.y) labels[index({x,z})]=-1;
            }
        };
        obstacle(core.lift);
        obstacle(core.stairs.inset(-.12f));
        for (const auto& p:layout.parts)
            if (p.solid && p.hi.y>base+.15f && p.lo.y<base+phys::Player::kHeight)
                obstacle({{p.lo.x,p.lo.z},{p.hi.x,p.hi.z}});
        flood();
    }

    int index(glm::ivec2 cell) const { return cell.y*width+cell.x; }
    glm::ivec2 grid(glm::vec2 at) const {
        return glm::clamp(glm::ivec2((at-bounds.min)/step),glm::ivec2(0),glm::ivec2(width-1,depth-1));
    }
    int at(glm::vec2 p) const { return labels[index(grid(p))]; }
    void flood() {
        int component=0;
        std::vector<glm::ivec2> queue;
        for (int z=0;z<depth;++z) for (int x=0;x<width;++x) {
            const glm::ivec2 start(x,z);
            if (labels[index(start)]) continue;
            labels[index(start)]=++component;
            queue.clear();
            queue.push_back(start);
            for (std::size_t k=0;k<queue.size();++k) {
                const auto here=queue[k];
                for (auto d:{glm::ivec2(1,0),glm::ivec2(-1,0),glm::ivec2(0,1),glm::ivec2(0,-1)}) {
                    const auto p=here+d;
                    if (p.x<0 || p.y<0 || p.x>=width || p.y>=depth || labels[index(p)]) continue;
                    labels[index(p)]=component;
                    queue.push_back(p);
                }
            }
        }
    }
};

inline void paths() {
    int checked=0;
    for (int seed=0;seed<20;++seed) {
        const glm::vec2 size(9.5f+(seed%5)*5.45f,8.8f+(seed%7)*2.65f);
        const auto ground=apartments::streetUse(Footprint{{0,0},size-.24f},seed,true);
        auto b=block(seed,size,ground);
        const auto p=interiorPlan(b,{0,0});
        CAPTURE(seed); CAPTURE(size.x); CAPTURE(size.y);
        REQUIRE(p);
        REQUIRE(p->shaft);
        REQUIRE(p->stairs);
        CHECK(p->enclosed);
        CHECK(p->switchback);
        const apartments::Core core(b.footprint,seed);
        CHECK(p->stairs->min==core.stairs.min);
        for (int i=0;i<6;++i) {
            CAPTURE(i);
            const float y=i ? p->floors[i].base : p->door.y;
            const auto layout=interiorLayout(*p,i);
            const Route route(core,layout,y);
            const int entrance=route.at({p->door.x,p->door.z-.97f});
            REQUIRE(entrance>0);
            const auto lift=p->liftAt(i);
            CHECK(entrance==route.at({lift.x,lift.z}));
            for (float dx:{-.61f,.61f}) CHECK(entrance==route.at({p->stairs->centre().x+dx,p->stairs->min.y-.64f}));
            for (std::size_t u=0;u<layout.units.size();++u) {
                const auto& unit=layout.units[u];
                CAPTURE(u); CAPTURE(unit.rooms);
                ++checked;
                CHECK(route.at(unit.entry)==entrance);
                int rooms=0;
                for (const auto& room:layout.rooms) {
                    if (room.unit!=u+1) continue;
                    const auto at=room.bounds.centre();
                    CAPTURE(at.x); CAPTURE(at.y);
                    CHECK(route.at(at)==entrance);
                    ++rooms;
                }
                CHECK(rooms==unit.rooms);
            }
            if (!i) {
                std::set<int> stores;
                for (const auto& door:p->shopDoors) {
                    const auto code=route.at({door.at.x,door.at.z-1.1f});
                    CHECK(code>0);
                    CHECK(code!=entrance);
                    CHECK(stores.insert(code).second);
                }
                for (const auto& room:layout.rooms)
                    if (room.use==RoomUse::Sales || room.use==RoomUse::Stock)
                        CHECK(stores.contains(route.at(room.bounds.centre())));
            }
        }
    }
    MESSAGE(checked<<" apartment entrances checked at player width");
    CHECK(checked>200);
}

inline void shopDoors() {
    for (auto use:{StreetLevel::Shops,StreetLevel::LeftShop,StreetLevel::RightShop}) {
        const auto b=block(208,{20.f,20.f},use);
        const auto p=interiorPlan(b,{2048.,-2048.});
        REQUIRE(p);
        const int stores=use==StreetLevel::Shops ? 2 : 1;
        CHECK(int(p->shopDoors.size())==stores);
        const auto shell=interiorShell(*p);
        mesh_checks::checkValid(shell.mesh,.48f);
        phys::World world;
        world.addStatic(shell.collision);
        world.step();
        vk::DrawUniforms uniforms{};
        interiorOpenings(uniforms,*p,p->origin,{},0,1.f);
        CHECK(uniforms.uOpeningCount==1+stores);
        auto intact=*p;
        int hit=0;
        p->entrances([&](auto at,auto aperture) {
            CAPTURE(hit);
            // The same bay cannot also be a breakable window. A duplicate
            // opening makes a door-height gap look like damaged frontage.
            CHECK_FALSE(intact.breakWindow(p->world(at+glm::vec3(0,1.34f,-.1f))));
            const auto hole=uniforms.uOpenings[2*hit++].value;
            CHECK(glm::distance(p->world(at),p->origin+glm::dvec3(hole))<.001);
            CHECK(hole.w==aperture.x);
            const auto start=p->world(at+glm::vec3(0,1.f,1.f));
            const auto facing=glm::vec3(-p->front.x,0,-p->front.y);
            CHECK(world.sphereCast(start,facing,2.1f,.3f)>2.f);
        });
        CHECK(intact.broken.empty());
        const auto& f=p->floors.front();
        const auto wall=footprintWalls(f.bounds.min,f.bounds.max,f.base)[0];
        const float edge=std::min(f.facade.corner,wall.width*.25f);
        const auto bays=repeatAlong(wall.width-2.f*edge,f.facade.bay);
        int windows=0;
        for (int bay=0;bay<bays.count;++bay) {
            if (!shopBay(use,bay,bays.count) || shopDoor(use,bay,bays.count)) continue;
            const auto glass=p->world(wall.frame.at(edge+bays.centre(bay),1.37f,-.1f));
            CHECK(intact.breakWindow(glass));
            CHECK_FALSE(intact.breakWindow(glass));
            ++windows;
        }
        CHECK(windows>=stores);
    }
}

inline void stairs() {
    for (auto size:{glm::vec2(9.5f,8.8f),glm::vec2(18.f,23.f)}) {
        auto b=block(407,size,StreetLevel::Housing);
        b.forward={0,1};
        const auto plan=interiorPlan(b,{0,0});
        REQUIRE(plan);
        const auto& p=*plan;
        const auto& s=*p.stairs;
        const auto shell=interiorShell(p);
        phys::World world;
        world.addStatic(shell.collision);
        const float side=s.centre().x<p.door.x ? -1.f : 1.f;
        const float x=s.min.x+s.size().x*.25f;
        const auto lift=p.liftAt(0);
        CAPTURE(size.x); CAPTURE(size.y);
        phys::Player player(world,p.world({p.door.x,p.door.y+.03f,lift.z}));
        const auto walk=[&](glm::vec2 direction,auto arrived) {
            for (int step=0;step<600;++step) {
                player.step({.move=direction,.walk=true},phys::World::kStep);
                world.step();
                if (arrived(p.local(player.position()))) return true;
            }
            return false;
        };
        REQUIRE(walk({side,0},[&](auto q){return (q.x-x)*side>=0;}));
        REQUIRE(walk({0,1},[&](auto q){return q.z>s.max.y-.626f;}));
        REQUIRE(walk({1,0},[&](auto q){return q.x>s.centre().x+s.size().x*.24f;}));
        REQUIRE(walk({0,-1},[&](auto q){return q.z<lift.z+.07f;}));
        REQUIRE(walk({-side,0},[&](auto q){return std::abs(q.x-p.door.x)<.12f;}));
        CHECK(std::abs(p.local(player.position()).y-p.floors[1].base)<.07f);
    }
}

}
