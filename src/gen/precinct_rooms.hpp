#pragma once

#include "gen/interior.hpp"

namespace gen::station {

inline InteriorLayout rooms(const InteriorPlan& plan,int index) {
    InteriorLayout out;
    const auto& floor=plan.floors[index];
    const auto b=floor.bounds.inset(.38f);
    const auto y=index ? floor.base : plan.door.y;
    const bool headquarters=plan.facility==Facility::Headquarters;
    const float s=plan.stairs->centre().x<0 ? 1.f : -1.f;
    const auto dark=Surface{Material::TrimPaint,{.059f,.082f,.122f}};
    const auto navy=Surface{Material::TrimPaint,{.082f,.188f,.362f}};
    const auto ivory=Surface{Material::TrimPaint,{.838f,.831f,.764f}};
    const auto desk=Surface{Material::TrimPaint,{.453f,.296f,.178f}};
    const auto part=[&](float x,float z,float w,float d,float low,float high,Surface finish,bool solid=false) {
        const auto side=s*x;
        out.parts.push_back({{side-w,y+low,z-d},{side+w,y+high,z+d},finish,solid});
    };
    const auto chair=[&](float x,float z,float face,bool officer=true) {
        part(x,z,.257f,.23f,.34f,.45f,navy,true);
        out.seats.push_back({{s*x,y+.45f,z},{0,face},officer});
        part(x,z-face*.229f,.257f,.058f,.41f,.93f,navy,true);
        part(x,z,.042f,.042f,0,.37f,dark);
        part(x,z,.215f,.221f,0,.04f,dark);
    };
    const auto workstation=[&](float x,float z) {
        part(x,z,1.05f,.52f,.72f,.81f,desk,true);
        for (float side:{-1.f,1.f}) part(x+side*.93f,z,.049f,.43f,0,.72f,dark,true);
        for (float dx:{-.41f,.41f}) {
            part(x+dx,z-.16f,.055f,.046f,.81f,1.05f,dark);
            part(x+dx,z-.16f,.387f,.038f,.942f,1.453f,dark);
            part(x+dx,z-.113f,.356f,.012f,.967f,1.425f,navy);
            for (int i=0;i<5;++i) {
                const float h=.999f+i*.093f;
                part(x+dx-.06f,z-.097f,.18f+.07f*(i%3),.007f,h,h+.025f,ivory);
            }
        }
        part(x,z+.24f,.27f,.096f,.81f,.835f,dark);
        chair(x,z+.908f,-1);
    };
    out.rooms.push_back({index ? RoomUse::Dispatch : RoomUse::Lobby,b});
    if (!index) {
        const float span=std::min(2.42f,(b.max.x-1.6f)*.5f);
        const float cx=1.38f+span,z=b.max.y-2.37f;
        part(cx,z,span,.41f,0,1.07f,navy,true);
        part(cx,z,span+.055f,.46f,1.07f,1.16f,ivory);
        part(cx,z+.421f,span,.016f,.169f,.252f,ivory);
        part(cx,z-.1f,.046f,.044f,1.16f,1.33f,dark);
        part(cx,z-.1f,.38f,.04f,1.312f,1.778f,dark);
        chair(cx,z-1.08f,1.f);
        if (headquarters) {
            for (int i=0;i<4;++i) chair(-2.2f-.73f*i,b.max.y-1.77f,-1.f,false);
            part(-4.f,b.max.y-3.54f,1.6f,.37f,0,.47f,desk,true);
            part(-4.f,b.max.y-3.54f,1.64f,.4f,.47f,.54f,ivory);
        }
    }
    const float front=b.max.y-(index ? 1.63f : 5.57f);
    for (float z=front;z>b.min.y+1.24f;z-=3.29f) {
        for (float x=2.76f;x<b.max.x-1.21f;x+=3.58f) {
            workstation(x,z);
            if (headquarters && z>b.min.y+7.f) workstation(-x,z);
        }
    }
    return out;
}

}
