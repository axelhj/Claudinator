#pragma once

#include "gen/apartment_furniture.hpp"
#include "gen/apartment_prints.hpp"
#include "gen/service_letters.hpp"

#include <string>

namespace gen::apartments {

struct Builder {
    InteriorLayout out;
    const InteriorPlan& plan;
    int level;
    Floor floor;
    float base,ceiling;
    Surface color;

    Builder(const InteriorPlan& p,int index)
        : plan(p),level(index),
          floor(p.floors[index].bounds,p.seed,index,p.floors.front().facade.street),
          base(index ? p.floors[index].base : p.door.y),ceiling(p.floors[index].top-.16f) {
        constexpr glm::vec3 colors[]={{.206f,.353f,.37f},{.418f,.271f,.218f},{.275f,.367f,.42f},
                                       {.347f,.411f,.334f},{.51f,.377f,.216f}};
        color={Material::TrimPaint,colors[rng::hash(p.seed,0xF5C,level)%5]};
    }

    void box(glm::vec2 a,glm::vec2 b,float lo,float hi,Surface surface,bool solid=false) {
        const auto min=glm::min(a,b),max=glm::max(a,b);
        if (min.x+.011f>max.x || min.y+.011f>max.y || lo+.011f>hi) return;
        out.parts.push_back({{min.x,base+lo,min.y},{max.x,base+hi,max.y},surface,solid});
    }

    void wall(const Partition& p,bool corridor=false) {
        constexpr float opening=Partition::opening,top=2.19f;
        const auto span=[&](float a,float b,float w,float y0,float y1,Surface s,bool solid=false) {
            if (b<=a+.013f) return;
            box(p.point(a)-w*p.normal(),p.point(b)+w*p.normal(),y0,y1,s,solid);
        };
        const auto run=[&](float a,float b) {
            span(a,b,.059f,0,ceiling-base,paper,true);
            span(a,b,.071f,0,.104f,oak);
            if (corridor) {
                span(a,b,.064f,.106f,.802f,color);
                span(a,b,.077f,.802f,.837f,oak);
            }
        };
        float a=p.a;
        for (int i=0;i<p.count;++i) {
            const float entry=p.doors[i],left=entry-opening,right=entry+opening;
            run(a,left);
            span(left,right,.059f,top,ceiling-base,paper,true);
            for (float end:{left,right}) span(end-.039f,end+.039f,.088f,.012f,top,oak);
            span(left-.04f,right+.04f,.088f,top-.041f,top+.035f,oak);
            if (corridor) {
                const auto n=p.normal()*(p.at<floor.core.x ? 1.f : -1.f);
                box(p.point(entry-.286f)+n*.058f,p.point(entry+.286f)+n*.083f,top+.094f,top+.367f,color);
            }
            a=right;
        }
        run(a,p.b);
    }

    void apartment(const Suite& s) {
        const auto id=std::uint16_t(out.units.size()+1);
        out.units.push_back({s.bounds,s.door(),s.rooms});
        const auto key=rng::hash(plan.seed,0xCC71,level,id);
        const Rooms rooms(s,key);
        for (const auto& divider:rooms.walls) wall(divider);
        for (const auto& room:rooms.rooms) {
            out.rooms.push_back({room.use,room.bounds,id});
            Furniture furniture{out,base,room,rooms.passages(room,s.door()),
                                Rng(rng::hash(key,out.rooms.size()))};
            furniture.furnish(s.rooms);
            if (room.use==RoomUse::Living) {
                const auto centre=room.bounds.centre();
                const auto h=glm::min(.28f*room.bounds.size(),glm::vec2(1.31f,1.76f));
                box(centre-h,centre+h,-.009f,.014f,{Material::Cloth,color.tint});
                box(centre-h+.095f,centre+h-.095f,.008f,.022f,{Material::Cloth,color.tint*1.42f});
            }
        }
    }

    void services(const Suite& s) {
        const auto& c=floor.core;
        // An undersized strip behind the shaft is a service cupboard.
        // On wider blocks a separate apartment uses its own landing door.
        const float x=s.inner(),z=c.landing();
        const float width=std::min(1.39f,s.bounds.size().x-.12f);
        if (width<.24f) return;
        const auto u=x+s.side*.081f;
        box({u,z-.713f},{u+s.side*width,z+.713f},0,2.32f,steel,true);
        box({u,z-.68f},{x+s.side*.053f,z+.68f},.069f,2.24f,paper);
        for (int i=-4;i<=4;++i)
            box({u,z+i*.14f-.045f},{x+s.side*.022f,z+i*.14f+.045f},1.6f,1.712f,ink);
    }

    void lounge(const Suite& s) {
        if (s.bounds.size().y<1.6f) return;
        out.rooms.push_back({RoomUse::Lobby,s.bounds});
        Fixture bench{out,base,{s.outer()-.1f*s.side,s.bounds.centre().y},{0,1},{-s.side,0}};
        bench.sofa(std::min(2.15f,s.bounds.size().y-.21f),{Material::Cloth,color.tint});
    }

    void shop(const Suite& s) {
        const bool stock=s.use==Use::Stock;
        out.rooms.push_back({stock ? RoomUse::Stock : RoomUse::Sales,s.bounds});
        constexpr glm::vec3 labels[]={{.78f,.217f,.107f},{.153f,.386f,.437f},{.765f,.624f,.265f},
                                      {.49f,.541f,.29f},{.681f,.378f,.266f}};
        Rng r(rng::hash(plan.seed,0x5E11,s.side>0));
        const auto lo=s.bounds.min,hi=s.bounds.max;
        const auto shelves=[&](float x,float a,float b) {
            for (float z=a+1.26f;z<b-1.42f;z+=2.72f) {
                box({x-.232f,z-1.19f},{x+.232f,z+1.19f},0,.22f,steel,true);
                for (auto end:{z-1.18f,z+1.18f}) box({x-.23f,end-.021f},{x+.23f,end+.021f},0,1.775f,oak,true);
                for (int i=0;i<4;++i) {
                    const float y=.226f+i*.481f;
                    box({x-.23f,z-1.18f},{x+.23f,z+1.18f},y,y+.045f,paper,true);
                    for (int j=-3;j<=3;++j) {
                        const float v=z+j*.309f;
                        box({x-.172f,v-.144f},{x+.172f,v+.144f},y+.045f,y+r.uniform(.226f,.427f),
                            {Material::TrimPaint,r.pick(labels)});
                    }
                }
            }
        };
        shelves(s.outer()-.419f*s.side,lo.y,hi.y-.81f);
        if (stock) return;
        shelves(s.inner()+.419f*s.side,lo.y,hi.y-5.01f);
        Fixture counter{out,base,{s.inner()+.134f*s.side,hi.y-3.151f},{0,1},{s.side,0}};
        counter.box(0,.362f,1.241f,.354f,.03f,1.026f,color,true);
        counter.box(0,.378f,1.266f,.398f,1.026f,1.112f,paper);
        counter.box(-.38f,.381f,.23f,.192f,1.112f,1.23f,ink);
        counter.box(-.55f,.39f,.033f,.172f,1.23f,1.533f,steel);
        counter.plant(.941f,.313f,1.112f);
    }

    void hall() {
        const auto& c=floor.core;
        const auto rear=c.shell.min.y,front=c.shell.max.y,x=c.x;
        const auto use=floor.street==StreetLevel::Shops ? RoomUse::Lobby : RoomUse::Hall;
        out.rooms.push_back({use,{{c.hallway(-1),rear},{c.hallway(1),front}}});
        // Tile border and the floor indicator above the call button.
        box({x-Core::hall+.065f,rear},{x+Core::hall-.065f,front},-.013f,.012f,
            {Material::FloorTile,{.788f,.779f,.737f}});
        for (float sign:{-1.f,1.f}) {
            const float u=c.hallway(sign)-sign*.174f;
            box({u-.034f,rear},{u+.034f,front},.003f,.019f,color);
        }
        const float u=c.lift.centre().x,z=c.lift.max.y;
        box({u-.28f,z+.151f},{u+.28f,z+.19f},2.354f,2.621f,color);
    }

    InteriorLayout build() {
        hall();
        const auto& c=floor.core;
        for (const auto& s:floor.spaces) {
            const auto lo=s.bounds.min,hi=s.bounds.max;
            const bool flat=s.use==Use::Apartment;
            const bool side=std::abs(s.inner()-c.x)>Core::edge-.1f;
            if (s.use!=Use::Lounge) wall({true,s.inner(),lo.y,hi.y,{s.entry},int(flat)},true);
            if (!side && lo.y>c.shell.min.y+.05f) {
                const bool stock=s.use==Use::Shop && s.side==c.side && c.outerWidth()>=3.35f;
                const auto x=c.x+s.side*(Core::edge+.5f*c.outerWidth());
                wall({false,lo.y,lo.x,hi.x,{x},int(stock)});
            }
            switch (s.use) {
            case Use::Apartment: apartment(s); break;
            case Use::Services: services(s); break;
            case Use::Shop:
            case Use::Stock: shop(s); break;
            case Use::Lounge: lounge(s); break;
            }
        }
        return std::move(out);
    }
};

inline void numbers(MeshBuilder& m,const InteriorPlan& p,const InteriorLayout& layout,int index) {
    const auto& f=p.floors[index];
    const auto y=index ? f.base : p.door.y;
    m.surface=paper;
    if (p.shaft) {
        const Frame front{{p.shaft->centre().x,y,p.shaft->max.y},{1,0,0},{0,1,0},{0,0,1}};
        lettering::text(m,front,0,2.49f,.196f,std::to_string(index+1),.18f,false);
    }
    for (std::size_t i=0;i<layout.units.size();++i) {
        const auto& u=layout.units[i];
        const float sign=u.bounds.centre().x<u.entry.x ? 1.f : -1.f;
        const Frame front{{u.entry.x,y,u.entry.y},{0,0,-sign},{0,1,0},{sign,0,0}};
        lettering::text(m,front,0,2.42f,.09f,std::to_string(100*(index+1)+i+1),.181f,false);
    }
    prints(m,layout,y,rng::hash(p.seed,index,0xCC57));
}

}
