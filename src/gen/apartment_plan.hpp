#pragma once

#include "gen/building.hpp"
#include "gen/street_level.hpp"

#include <algorithm>
#include <cmath>

namespace gen::apartments {

// A double-loaded corridor links the front entrance to a transverse
// landing. The elevator and the stair face one another across it.
struct Core {
    static constexpr float lining=.23f, hall=.962f, edge=hall+3.12f;
    Footprint shell;
    Footprint stairs,lift;
    float x,side;
    Core(Footprint box,std::uint64_t seed) :
        shell(box.inset(lining)),x(shell.centre().x),side(rng::hash(seed,0x431F)%2 ? 1.f : -1.f) {
        const float u=x+side*(hall+1.56f);
        const float rear=shell.min.y;
        lift={{u-1.23f,rear+.112f},{u+1.23f,rear+2.25f}};
        const float end=std::min(rear+8.37f,shell.max.y-.174f);
        stairs={{u-1.287f,rear+4.17f},{u+1.287f,end}};
    }
    float landing() const { return (stairs.min.y+lift.max.y)*.5f; }
    float limit() const { return std::min(stairs.max.y+.192f,shell.max.y); }
    float sideWidth() const { return .5f*shell.size().x-hall; }
    float outerWidth() const { return .5f*shell.size().x-edge; }
    float frontage() const { return shell.max.y-limit(); }
    float hallway(float sign) const { return x+hall*sign; }
    float wall(float sign) const { return sign<0 ? shell.min.x : shell.max.x; }
};

// Each shop takes the full street frontage on its side of the lobby.
// Reserve two independent street doors only when both sides can fit.
inline StreetLevel streetUse(Footprint box,std::uint64_t seed,bool central) {
    const auto key=rng::hash(seed,0xF54E);
    if (key%100>=(central ? 74u : 38u)) return StreetLevel::Housing;
    const Core c(box,seed);
    if (c.sideWidth()<4.45f || c.frontage()<4.13f) return StreetLevel::Housing;
    if ((key/100)%5<2) return StreetLevel::Shops;
    return c.side<0 ? StreetLevel::RightShop : StreetLevel::LeftShop;
}

enum class Use { Apartment, Shop, Stock, Lounge, Services };

// Every suite has one door into the public circulation space. A stock
// room connects to the shop in front of it and has no door to the hall.
struct Suite {
    Footprint bounds;
    float side,entry;
    int rooms;
    Use use;
    float inner() const { return side>0 ? bounds.min.x : bounds.max.x; }
    float outer() const { return side>0 ? bounds.max.x : bounds.min.x; }
    glm::vec2 door() const { return {inner(),entry}; }
};

inline int capacity(glm::vec2 span) {
    if (span.x>=6.16f) {
        if (span.y<5.68f) return 2;
        if (span.y<6.94f || span.x<9.5f) return 3;
        return span.x<12.36f ? 5 : 7;
    }
    return span.y>=9.3f ? 3 : span.y>=7.7f ? 2 : 1;
}

// Floor pairs use offset room counts and complementary cuts. A narrow
// block still gets different door positions and studio configurations.
inline int countRooms(glm::vec2 span,std::uint64_t key,int level) {
    const int max=capacity(span);
    if (max<=1) return 1;
    const int min=max>=5 ? 3 : 1;
    return min+int((key+std::uint64_t(level))%unsigned(1+max-min));
}

struct Floor {
    Core core;
    StreetLevel street;
    std::vector<Suite> spaces;

    Floor(Footprint box,std::uint64_t seed,int level,StreetLevel use)
        : core(box,seed),street(level ? StreetLevel::Housing : use) {
        const auto rear=core.shell.min.y,front=core.shell.max.y;
        const auto space=[&](float side,float inner,float a,float b,float entry,Use purpose) {
            if (b<=a+.03f) return;
            const auto x=core.x+inner*side;
            const auto wall=core.wall(side);
            const Footprint bounds{{std::min(x,wall),a},{std::max(x,wall),b}};
            const auto key=rng::hash(seed,0xBA54,spaces.size());
            const int rooms=purpose==Use::Apartment ? countRooms(bounds.size(),key,level) : 0;
            spaces.push_back({bounds,side,entry,rooms,purpose});
        };
        for (auto side:{-1.f,1.f}) {
            const bool lift=side==core.side;
            const bool shop=shopSide(street,side>0);
            if (lift && core.outerWidth()>.08f) {
                const auto type=core.outerWidth()<3.35f ? Use::Services : shop ? Use::Stock : Use::Apartment;
                space(side,Core::edge,rear,core.limit(),core.landing(),type);
            }
            const float a=lift ? core.limit() : rear;
            const float length=front-a;
            if (shop) {
                space(side,Core::hall,a,front,front,Use::Shop);
                continue;
            }
            if (length<3.83f) {
                space(side,Core::hall,a,front,(a+front)*.5f,Use::Lounge);
                continue;
            }
            const auto key=rng::hash(seed,0x604E,side>0);
            const auto span=core.sideWidth();
            const auto target=span<5.f ? 7.65f : span<9.5f ? 6.86f : 8.82f;
            const int cap=std::clamp(int(length/3.83f),1,5);
            const int typical=std::clamp(int(length/target+.5f),1,cap);
            const int count=std::min(cap,typical+int((level+key)%2));
            Rng r(rng::hash(key,level));
            float start=a;
            for (int i=0;i<count;++i) {
                const auto spacing=(front-start)/(count-i);
                const auto room=std::min(.82f,std::max(0.f,spacing-3.83f));
                const auto end=i+1==count ? front : start+spacing+r.uniform(-room,room);
                const float entry=(start+end)*.5f+r.uniform(-.135f,.135f);
                space(side,Core::hall,start,end,entry,Use::Apartment);
                start=end;
            }
        }
    }
};

}
