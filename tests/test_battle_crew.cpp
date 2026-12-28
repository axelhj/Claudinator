#include "battle_crew.hpp"
#include "battle_contact.hpp"
#include "military_people.hpp"

#include <doctest.h>
#include <algorithm>
#include <cmath>

namespace {

using namespace battle;

std::vector<Unit> squad() {
    std::vector<Unit> out;
    for (int id=1;id<=23;++id)
        out.push_back({Kind::Infantry,2,7,id,{},{},0,false,0,true,true,1,false});
    return out;
}

Dugout position(int seats) {
    Dugout d;
    d.key=0x90001;
    d.centre={5621.12,154.47,-8053.84};
    d.front={.6,-.8};
    d.seats=seats;
    d.shelter=true;
    return d;
}

TEST_CASE("Battle reports construction and associates completed work with the exact defending group") {
    Host opening(9,0);
    REQUIRE_FALSE(opening.works().empty());
    for (const auto& w:opening.works()) CHECK_FALSE(w.complete);
    for (const auto& u:opening.units()) CHECK(u.work==0);
    Host h;
    REQUIRE(h.works().size()>=opening.works().size());
    int occupied=0;
    for (const auto& u:h.units()) {
        if (!u.work) continue;
        ++occupied;
        REQUIRE(std::size_t(u.work)<=h.works().size());
        const auto& w=h.works()[u.work-1];
        CHECK(w.id==u.work);
        CHECK(w.side==u.side);
        CHECK(w.group==u.group);
        CHECK(w.complete);
        CHECK(w.ditch);
        CHECK(u.dug);
        CHECK(u.id>0);
        if (u.sheltered) CHECK(w.shelter);
    }
    REQUIRE(occupied>0);
    const Turn saved=h;
    h.advance(h.untilImpact());
    for (const auto& old:saved.works()) {
        REQUIRE(std::size_t(old.id)<=h.works().size());
        const auto& w=h.works()[old.id-1];
        CHECK(w.at==old.at);
        CHECK(w.side==old.side);
        CHECK(w.group==old.group);
    }
}

TEST_CASE("a shelter order uses every seat once and guards hold clear of the opening") {
    for (int chairs:{5,7}) {
        auto d=position(chairs);
        auto members=squad();
        Crew crew;
        for (auto& u:members) u.sheltered=true;
        std::vector<glm::vec3> positions;
        int seated=0;
        for (auto& u:members) {
            auto p=crew.place(u,u.identity(9),&d,0.,members);
            REQUIRE(p);
            auto at=d.local(p->at);
            for (auto prev:positions) CHECK(glm::distance(prev,at)>.62f);
            positions.push_back(at);
            if (p->posture==Posture::Seated) {
                auto centre=d.seat(seated++);
                centre.y+=.46f;
                CHECK(glm::distance(at,centre)<.001f);
                CHECK(std::abs(std::sin(p->heading)*d.front.y-std::cos(p->heading)*d.front.x)>.999);
            } else {
                CHECK(p->posture==Posture::Crouching);
                CHECK(std::abs(at.x)>1.f);
                CHECK(at.y==doctest::Approx(d.floor(at.x)));
                CHECK(glm::distance(Crew::map(d,u),glm::dvec2(p->at.x,p->at.z))<.001);
            }
        }
        CHECK(seated==chairs);
        auto lost=*crew.place(members.front(),members.front().identity(9),&d,0.,members);
        crew.casualty(lost);
        CHECK(d.local(lost.at).y==doctest::Approx(-4.53f));
        members.erase(members.begin());
        const auto p=crew.place(members.front(),members.front().identity(9),&d,.1,members);
        REQUIRE(p);
        CHECK(glm::distance(d.local(p->at),positions[1])<.001f);
        d.shelter=false;
        for (auto& u:members) {
            auto survivor=crew.place(u,u.identity(9),&d,.2,members);
            REQUIRE(survivor);
            CHECK(d.local(survivor->at).y>=-1.56f);
        }
    }
}

TEST_CASE("guards climb only in the opening, exchange duty and leave via the two ramps") {
    const auto d=position(7);
    auto members=squad();
    Crew crew;
    bool up=false,down=false;
    int present=0;
    std::array<glm::vec3,24> last{};
    for (int tick=0;tick<800;++tick) {
        const double now=tick*.1;
        const bool leaving=now>=45.;
        if (leaving) for (auto& u:members) u.work=0,u.dug=false;
        int active=0,climbers=0;
        for (const auto& u:members) {
            const auto p=crew.place(u,u.identity(9),leaving ? nullptr : &d,now,members);
            if (!p) {
                REQUIRE(leaving);
                CHECK(std::abs(last[u.id].x)>9.7f);
                continue;
            }
            auto at=d.local(p->at);
            ++active;
            if (p->posture==Posture::Climbing) {
                ++climbers;
                CHECK(std::abs(at.x)<.001f);
                CHECK(std::abs(at.z)<.25f);
                up|=at.y>last[u.id].y;
                down|=at.y<last[u.id].y;
            }
            if (at.y< -1.56f && at.y> -4.f) CHECK(p->posture==Posture::Climbing);
            if (tick) CHECK(glm::distance(at,last[u.id])<.54f);
            last[u.id]=at;
        }
        if (!leaving) CHECK(active==23);
        CHECK(climbers<=1);
        present=active;
    }
    CHECK(up);
    CHECK(down);
    CHECK(present==0);
}

TEST_CASE("a ladder allows only one climber and becomes available again on a loss") {
    const auto d=position(5);
    auto members=squad();
    Crew crew;
    phys::World world;
    Contact contact(world);
    bool met=false;
    for (int tick=0;tick<340 && !met;++tick) {
        const double now=tick*.1;
        const bool visiting=now>=23. && now<27.;
        for (const auto& u:members) {
            auto p=crew.place(u,u.identity(9),&d,now,members,visiting);
            REQUIRE(p);
            if (visiting) CHECK_FALSE(p->moving);
            if (p->posture!=Posture::Climbing) continue;
            CHECK(p->ladder==d.key);
            contact.begin();
            contact.add(*p);
            CHECK(contact.ladderBusy(d.key));
            CHECK_FALSE(contact.ladderBusy(d.key+1));
            contact.hit(p->key,weapons::spec(weapons::Id::Machine),false);
            CHECK_FALSE(contact.ladderBusy(d.key));
            met=true;
            break;
        }
    }
    REQUIRE(met);
    crew.forget(2,7);
    CHECK(crew.lastSite(members.front().identity(9))==0);
}

TEST_CASE("seated guards plant their boots on the floor and climbers alternate steps") {
    const People people(42);
    const auto rest=anim::humanJoints({});
    std::vector<int> variants;
    std::vector<glm::dvec3> position;
    std::vector<glm::mat4> joints;
    for (auto pose:{Posture::Seated,Posture::Climbing}) {
        for (float phase:{-1.57f,1.57f}) {
            joints.clear();
            military::append(people,{},0.f,1,military::Role::Infantry,phase,pose==Posture::Climbing,
                             variants,position,joints,pose);
            const auto foot=[&](int side) {
                return glm::vec3(joints[side]*glm::vec4(rest[side],1));
            };
            const auto l=foot(anim::bone::FootL),r=foot(anim::bone::FootR);
            if (pose==Posture::Seated) {
                CHECK(l.y==doctest::Approx(rest[anim::bone::FootL].y-.46f));
                CHECK(r.y==doctest::Approx(rest[anim::bone::FootR].y-.46f));
                CHECK(l.z>.37f);
                CHECK(r.z>.37f);
            } else {
                CHECK((r.y-l.y)*phase>.3f);
            }
        }
    }
}

}
