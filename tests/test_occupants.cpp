#include "anim/indoor_pose.hpp"
#include "gen/occupants.hpp"
#include "gen/apartment_plan.hpp"
#include "gen/parcel_geometry.hpp"
#include "gen/room_walk.hpp"

#include <doctest.h>
#include <set>

namespace {
using namespace gen;

struct Count {
    int walking{},seated{},floors{},homes{};
    std::set<std::uint64_t> ids;
};

bool clear(const std::vector<ColliderBox>& parts,glm::vec2 at,float y) {
    for (const auto& part:parts) {
        const auto lo=part.centre-part.half,hi=part.centre+part.half;
        if (hi.y<y+.12f || lo.y>y+1.79f) continue;
        const auto v=at-glm::clamp(at,glm::vec2(lo.x,lo.z),glm::vec2(hi.x,hi.z));
        if (glm::dot(v,v)<.266f*.266f) {
            MESSAGE("clip "<<lo.x<<","<<lo.y<<","<<lo.z<<" to "<<hi.x<<","<<hi.y<<","<<hi.z<<" base "<<y);
            return false;
        }
    }
    return true;
}

void check(const InteriorPlan& plan,int level,Count& stats,bool physical) {
    CAPTURE(plan.seed); CAPTURE(level);
    const auto& floor=plan.floors[level];
    const auto layout=interiorLayout(plan,level);
    const auto actors=occupants(plan,level);
    REQUIRE_FALSE(actors.empty());
    CHECK(actors==occupants(plan,level));
    CHECK(actors.size()<17u);
    ++stats.floors;
    const float y=level ? floor.base : plan.door.y;
    std::vector<ColliderBox> boxes;
    if (physical) {
        const auto shell=interiorShell(plan,level);
        const auto origin=grid::cellOrigin(shell.collision.cell);
        for (auto part:shell.collision.boxes) {
            if (part.forward!=plan.front) continue;
            const auto v=part.centre;
            part.centre=plan.local({origin.x+v.x,v.y,origin.y+v.z});
            boxes.push_back(part);
        }
    }
    const auto populated=[&](Footprint room) {
        return std::any_of(actors.begin(),actors.end(),[&](const auto& actor) {
            return indoor::contains(room,actor.route.front());
        });
    };
    if (plan.residentialBlock) {
        for (const auto& unit:layout.units) {
            ++stats.homes;
            CHECK(populated(unit.bounds));
        }
        for (const auto& room:layout.rooms) if (room.use==RoomUse::Sales) CHECK(populated(room.bounds));
    }
    for (const auto& person:actors) {
        REQUIRE_FALSE(person.route.empty());
        const auto start=person.route.front();
        CAPTURE(start.x); CAPTURE(start.y); CAPTURE(person.seat);
        CHECK(glm::length(person.facing)==doctest::Approx(1.f));
        CHECK(stats.ids.insert(person.id).second);
        if (person.seated()) {
            ++stats.seated;
            CHECK(person.route.size()==1u);
            CHECK(person.seat>.4f);
            CHECK(person.seat<.54f);
            const auto support=std::find_if(layout.parts.begin(),layout.parts.end(),[&](const auto& part) {
                const Footprint surface{{part.lo.x,part.lo.z},{part.hi.x,part.hi.z}};
                return part.solid && std::abs(part.hi.y-y-person.seat)<.004f && indoor::contains(surface,start);
            });
            CHECK(support!=layout.parts.end());
        } else {
            ++stats.walking;
            REQUIRE(person.route.size()>=2u);
            for (std::size_t k=1;k<person.route.size();++k) {
                const auto a=person.route[k-1],b=person.route[k];
                REQUIRE(glm::distance(a,b)>.1f);
                const int steps=int(glm::distance(a,b)*12)+1;
                for (int i=0;i<=steps;++i) {
                    const auto p=glm::mix(a,b,float(i)/steps);
                    if (!plan.hall) REQUIRE(parcel::inside(floor.bounds,plan.outline,p,.48f));
                    if (physical && !clear(boxes,p,y)) {
                        CAPTURE(p.x); CAPTURE(p.y);
                        FAIL_CHECK("indoor route clips an obstacle");
                        break;
                    }
                }
            }
        }
    }
}
}

TEST_CASE("indoor walkers and seated residents fit furnished floors across building types") {
    using namespace gen;
    Count stats;
    using Type=BuildingType;
    for (const auto type:{Type::Office,Type::Loft,Type::Villa,Type::Victorian,Type::RowHouse,
                         Type::Civic,Type::Warehouse,Type::HighRise,Type::Flex}) {
        for (int seed=0;seed<8;++seed) {
            Placement p;
            p.seed=seed+int(type)*100;
            p.type=type;
            CAPTURE(int(type));
            if (type==Type::RowHouse) {
                p.lot={{-2.85f,-4.95f},{2.85f,4.95f}};
                p.rowHouse=RowHouse::Owned;
                p.row={1,3,7};
            } else p.lot={{-25,-24},{25,24}};
            const auto plan=interiorPlan(p,{0,0});
            REQUIRE(plan);
            for (int level=0;level<std::min(3,int(plan->floors.size()));++level)
                check(*plan,level,stats,true);
        }
    }
    MESSAGE(stats.walking<<" walkers, "<<stats.seated<<" seated on "<<stats.floors<<" floors");
    CHECK(stats.seated>42);
    CHECK(stats.walking>42);
}

TEST_CASE("apartment residents occupy individual flats and every shop") {
    using namespace gen;
    Count stats;
    for (int seed=0;seed<42;++seed) {
        Placement p;
        p.seed=seed;
        p.type=BuildingType::Loft;
        p.apartments=4;
        const auto half=glm::vec2(5.47f+.82f*(seed%14),5.03f+.75f*(seed%11));
        p.lot={-half,half};
        p.street=apartments::streetUse(footprintOf(p.model()),seed,true);
        const auto plan=interiorPlan(p,{0,0});
        REQUIRE(plan);
        REQUIRE(plan->residentialBlock);
        for (int level=0;level<4;++level) check(*plan,level,stats,true);
    }
    MESSAGE(stats.walking<<" walkers, "<<stats.seated<<" seated, "<<stats.homes<<" dwellings");
    CHECK(stats.homes>340);
    CHECK(stats.seated>67);
    CHECK(stats.walking>147);
}

TEST_CASE("police desks stay staffed but occupants leave wrecked floors") {
    using namespace gen;
    Count stats;
    for (bool hq:{true,false}) for (int size=0;size<=5;++size) {
        Placement p;
        p.facility=hq ? Facility::Headquarters : Facility::PoliceOffice;
        p.seed=(hq ? 703 : 29)+size;
        const auto half=hq ? glm::mix(glm::vec2(11.85f,9.1f),glm::vec2(16.f,14.f),size*.2f)
                           : glm::mix(glm::vec2(4.7f,4.6f),glm::vec2(7.5f,8.f),size*.2f);
        p.footprint=p.lot={-half,half};
        auto plan=interiorPlan(p,{0,0});
        REQUIRE(plan);
        for (int level=0;level<int(plan->floors.size());++level) {
            CAPTURE(p.seed); CAPTURE(level);
            check(*plan,level,stats,true);
            const auto layout=interiorLayout(*plan,level);
            const auto clear=[&](Footprint spot) {
                return std::none_of(layout.parts.begin(),layout.parts.end(),[&](const auto& part) {
                    if (!part.solid) return false;
                    return part.lo.x<spot.max.x && part.hi.x>spot.min.x &&
                           part.lo.z<spot.max.y && part.hi.z>spot.min.y;
                });
            };
            CHECK(clear(*plan->stairs));
            if (plan->shaft) {
                CHECK(clear(*plan->shaft));
                CHECK(clear({{-1.14f,plan->shaft->max.y},{1.14f,half.y}}));
            }
            const auto people=occupants(*plan,level);
            REQUIRE_FALSE(people.empty());
            CHECK(people.front().officer);
            CHECK(people.front().seated());
            if (!level) CHECK(people.front().facing.y==1.f);
            if (hq) {
                const auto lift=plan->liftAt(level);
                const auto x=plan->stairs->max.x+1.12f;
                const auto z=plan->stairs->min.y-.96f;
                const auto distance=[&](glm::vec2 p,glm::vec2 a,glm::vec2 b) {
                    return glm::length(p-glm::clamp(p,a,b));
                };
                for (const auto& person:people) for (std::size_t i=1;i<person.route.size();++i) {
                    for (int j=0;j<=32;++j) {
                        const auto v=glm::mix(person.route[i-1],person.route[i],j/32.f);
                        if (!level) CHECK(distance(v,{lift.x,lift.z},{lift.x,plan->door.z})>.604f);
                        CHECK(distance(v,{x,lift.z},{lift.x,lift.z})>.604f);
                        CHECK(distance(v,{x,z},{x,lift.z})>.604f);
                    }
                }
            }
        }
        const auto& floor=plan->floors[1];
        plan->breaches.push_back({{},floor.base,floor.top,2.f});
        CHECK(occupants(*plan,1).empty());
        CHECK_FALSE(occupants(*plan,0).empty());
    }
}

TEST_CASE("indoor chair poses follow the seat and plant both feet on the floor") {
    using namespace anim;
    for (float height:{1.57f,1.8f,1.98f}) for (float seat:{.44f,.48f,.52f}) {
        const Build build{height<1.7f ? Sex::Female : Sex::Male,height,1.1f};
        const auto rig=humanRig(build);
        const auto rest=humanJoints(build);
        const auto at=[&](float t,float slump) {
            return globals(rig,chairPose(rig,build,seat,t,slump));
        };
        const auto a=at(0,0),b=at(1.f,0),c=at(1.f,1.f);
        CHECK(a[bone::Head][3].y>c[bone::Head][3].y+.04f);
        CHECK(a[bone::Head]!=b[bone::Head]);
        for (const auto* pose:{&a,&b,&c}) {
            const auto v=(*pose)[bone::Hips][3];
            CHECK(v.y>seat+.091f);
            CHECK(v.y<seat+.153f);
            for (int foot:{bone::FootL,bone::FootR}) {
                CHECK((*pose)[foot][3].y==doctest::Approx(rest[foot].y).epsilon(.0001));
                CHECK((*pose)[foot][3].z<-.29f);
            }
        }
    }
}

TEST_CASE("physics-only interiors match the rendered collision shell through damage and floor changes") {
    using namespace gen;
    int checked=0;
    const auto compare=[&](const InteriorPlan& plan,int level) {
        CAPTURE(plan.seed); CAPTURE(level); CAPTURE(plan.broken.size()); CAPTURE(plan.breaches.size());
        const auto reference=interiorShell(plan,level).collision;
        const auto actual=interiorCollision(plan,level);
        CHECK(actual.cell==reference.cell);
        CHECK(actual.triangles==reference.triangles);
        const auto same=[](const ColliderBox& a,const ColliderBox& b) {
            return a.centre==b.centre && a.half==b.half && a.forward==b.forward;
        };
        CHECK(std::equal(actual.boxes.begin(),actual.boxes.end(),
                         reference.boxes.begin(),reference.boxes.end(),same));
        ++checked;
    };
    using Type=BuildingType;
    const auto inspect=[&](Placement p) {
        p.centre={120,177};
        p.forward={.6f,.8f};
        p.footing=40.f;
        p.base=41.f;
        const auto origin=glm::dvec2(-3584512,2356992);
        auto plan=groundPlan(p,origin);
        if (!plan) return;
        compare(*plan,0);
        compare(*plan,-1);
        if (plan->use==InteriorUse::Barn || plan->use==InteriorUse::Shed) return;
        const int level=int(plan->floors.size())-1;
        if (level>0) compare(*plan,level);
        const auto& f=plan->floors.front();
        plan->broken.push_back({0,2,{{.9f,.36f},{2.1f,2.32f}}});
        compare(*plan,0);
        plan->breaches.push_back({{f.bounds.min.x,f.base+1.31f,f.bounds.centre().y},f.base,f.top,3.8f});
        compare(*plan,level);
        plan->breaches.push_back({{f.bounds.centre().x,f.base+1.2f,f.bounds.max.y},f.base,f.top,4.f,false,true});
        compare(*plan,-1);
    };
    for (auto type:{Type::Office,Type::Loft,Type::Villa,Type::Victorian,Type::RowHouse,
                   Type::Civic,Type::Warehouse,Type::HighRise,Type::Flex,Type::Barn,Type::Shed}) {
        for (int seed=0;seed<3;++seed) {
            Placement p;
            p.seed=seed+int(type)*100;
            p.type=type;
            if (type==Type::RowHouse) {
                p.lot={{-3.77f,-5.95f},{3.77f,5.95f}};
                p.rowHouse=RowHouse::Rented;
                p.row={1,3,7};
                p.partyWalls=10;
            } else p.lot={{-15,-14},{15,14}};
            inspect(p);
        }
    }
    for (const auto facility:{Facility::Headquarters,Facility::PoliceOffice}) {
        Placement p;
        p.facility=facility;
        p.seed=135;
        const auto half=facility==Facility::Headquarters ? glm::vec2{16,14} : glm::vec2{6,7};
        p.footprint=p.lot={-half,half};
        inspect(p);
    }
    Placement p;
    p.type=Type::Loft;
    p.seed=14;
    p.lot={{-9,-8},{9,8}};
    p.outline={town::Profile::StreetWing,22};
    inspect(p);
    p.outline={};
    p.apartments=8;
    for (auto use:{StreetLevel::Housing,StreetLevel::Shops,StreetLevel::LeftShop,StreetLevel::RightShop}) {
        p.street=use;
        inspect(p);
    }
    CHECK(checked>175);
    MESSAGE(checked<<" rendered and physics floors matched");
}
