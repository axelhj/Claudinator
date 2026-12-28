#pragma once

#include "gen/interior.hpp"

namespace gen {

// Keep both landings and the line from the entrance to the bottom stair
// open. The equipment runs along the wall opposite the stairwell.
inline InteriorLayout facilityRooms(const InteriorPlan& p, int index) {
    const auto& floor = p.floors[std::size_t(index)];
    const auto b = floor.bounds.inset(.38f);
    const float y = index ? floor.base : p.door.y;
    const float side = p.stairs && p.stairs->centre().x>0.f ? -1.f : 1.f;
    InteriorLayout layout;
    const auto part = [&](float x,float z,float w,float d,float low,float high,Surface s,bool solid=false) {
        layout.parts.push_back({{x*side-w,y+low,z-d},{x*side+w,y+high,z+d},s,solid});
    };
    constexpr Surface steel{Material::Aluminum,{.18f,.24f,.24f}};
    constexpr Surface black{Material::TrimPaint,{.038f,.045f,.058f}};
    constexpr Surface white{Material::TrimPaint,{.86f,.83f,.77f}};
    constexpr Surface oak{Material::TrimPaint,{.39f,.245f,.12f}};
    constexpr Surface red{Material::TrimPaint,{.77f,.043f,.03f}};
    constexpr Surface blue{Material::TrimPaint,{.048f,.15f,.31f}};
    constexpr Surface linen{Material::Cloth,{.86f,.84f,.72f}};
    constexpr Surface olive{Material::Cloth,{.25f,.295f,.15f}};
    const auto table = [&](float x,float z,float w,float d) {
        part(x,z,w,d,.72f,.81f,oak,true);
        for (float a : {-1.f,1.f}) for (float t : {-1.f,1.f})
            part(x+a*(w-.08f),z+t*(d-.08f),.038f,.038f,0,.72f,steel);
    };
    if (p.facility == Facility::Barracks) {
        layout.rooms.push_back({index ? RoomUse::Bedroom : RoomUse::Meeting,b});
        const Surface enamel{Material::TrimPaint,{.29f,.31f,.23f}};
        // Ventilated lockers, brass latches and a long changing bench.
        for (int i=0; i<6; ++i) {
            const float z = (i-2.5f)*.71f;
            part(7.7f,z,.32f,.347f,0,1.94f,steel,true);
            part(7.36f,z,.024f,.322f,.09f,1.89f,enamel);
            for (float h : {1.63f,1.69f,1.75f}) part(7.33f,z,.012f,.19f,h,h+.025f,black);
            part(7.31f,z+.22f,.026f,.024f,.93f,1.08f,white);
        }
        part(6.11f,0,.195f,1.89f,.39f,.46f,oak,true);
        for (float z : {-1.65f,0.f,1.65f}) part(6.11f,z,.151f,.039f,0,.39f,steel);
        if (!index) {
            table(3.43f,.28f,.72f,1.65f);
            for (float x : {2.31f,4.55f}) {
                part(x,.28f,.18f,1.63f,.38f,.46f,oak,true);
                for (float z : {-1.1f,1.6f}) part(x,z,.13f,.051f,0,.38f,steel);
            }
            // Briefing board on a freestanding easel, clear of the windows.
            for (float x : {2.12f,4.74f}) part(x,-2.62f,.052f,.05f,0,2.1f,steel,true);
            part(3.43f,-2.62f,1.5f,.055f,.82f,2.23f,oak,true);
            part(3.43f,-2.55f,1.42f,.019f,.89f,2.16f,enamel);
            for (int i=0;i<5;++i) {
                const float h=1.94f-i*.178f;
                part(2.84f,-2.52f,.58f-i*.049f,.012f,h,h+.022f,white);
            }
            part(4.09f,-2.52f,.37f,.012f,1.22f,1.93f,linen);
            return layout;
        }
        // Tubular metal bunks, folded throws, pillows and ladders.
        for (float mid : {-2.04f,3.26f}) for (float z : {-2.15f,0.f,2.15f}) {
            for (float end : {-1.f,1.f}) for (float face : {-1.f,1.f})
                part(mid+end*1.03f,z+face*.47f,.03f,.03f,0,1.96f,steel,true);
            for (float level : {.37f,1.47f}) {
                part(mid,z,1.052f,.477f,level-.09f,level,steel,true);
                part(mid,z,1.01f,.45f,level,level+.127f,linen,true);
                part(mid+.18f,z,.84f,.457f,level+.127f,level+.18f,olive);
                part(mid+.69f,z,.1f,.461f,level+.18f,level+.21f,enamel);
                part(mid-.79f,z,.175f,.31f,level+.13f,level+.215f,linen);
            }
            for (float face : {-.23f,.23f}) part(mid+1.068f,z+face,.025f,.022f,.07f,1.77f,steel);
            for (int rung=0; rung<5; ++rung) {
                const float h = .22f+.293f*rung;
                part(mid+1.068f,z,.022f,.23f,h,h+.039f,steel);
            }
        }
        return layout;
    }
    layout.rooms.push_back({index ? RoomUse::Dispatch : RoomUse::Lobby,b});
    if (!index) {
        // Reception and two rows of editing desks with paired displays.
        part(3.83f,b.max.y-2.2f,1.84f,.4f,.02f,1.09f,blue,true);
        part(3.83f,b.max.y-2.2f,1.91f,.47f,1.09f,1.18f,white);
        part(3.83f,b.max.y-1.785f,1.84f,.02f,.16f,.31f,red);
        for (float x : {2.34f,5.1f}) for (float z : {-3.35f,.48f}) {
            table(x,z,1.11f,.54f);
            for (float dx : {-.398f,.398f}) {
                part(x+dx,z-.22f,.05f,.04f,.81f,1.14f,steel);
                part(x+dx,z-.22f,.387f,.038f,1.01f,1.48f,black);
                part(x+dx,z-.169f,.36f,.017f,1.04f,1.45f,blue);
                part(x+dx,z-.15f,.36f,.012f,1.06f,1.12f,red);
            }
            part(x,z+.17f,.27f,.096f,.81f,.835f,black);
            part(x,z+.85f,.28f,.23f,.36f,.47f,blue,true);
            part(x,z+.85f,.06f,.06f,0,.36f,steel);
            part(x,z+1.07f,.28f,.04f,.39f,1.f,blue);
        }
        return layout;
    }
    // Broadcast wall, anchor desk, studio lights and two pedestal cameras.
    const float centre = 3.16f;
    part(centre,-4.47f,3.54f,.12f,0,3.14f,black,true);
    for (int i=-2; i<=2; ++i) {
        const float x=centre+i*1.37f;
        part(x,-4.32f,.667f,.039f,.49f,3.f,blue);
        for (int k=-3;k<=3;++k) {
            const float h = 1.13f + float(rng::hash(p.seed,i,k)%103)*.01f;
            part(x+k*.18f,-4.259f,.09f,.033f,.73f,h,steel);
            part(x+k*.18f,-4.216f,.09f,.018f,h,h+.042f,white);
        }
    }
    part(centre,-4.213f,3.41f,.032f,.53f,.78f,red);
    part(centre,-2.15f,1.85f,.5f,0,1.f,blue,true);
    part(centre,-1.62f,1.85f,.035f,.09f,.28f,red);
    part(centre,-2.15f,2.f,.65f,.99f,1.09f,white);
    for (float x : {1.65f,4.67f}) {
        part(x,1.97f,.38f,.36f,0,.11f,steel,true);
        part(x,1.97f,.081f,.082f,.11f,1.35f,steel,true);
        part(x,1.97f,.24f,.40f,1.35f,1.68f,black,true);
        part(x,1.47f,.13f,.105f,1.39f,1.63f,steel);
        part(x,1.97f,.052f,.04f,1.68f,1.75f,red);
        part(x,-.1f,.042f,.042f,2.93f,4.02f,black);
        part(x,-.1f,.46f,.23f,2.81f,3.f,steel);
        part(x,-.1f,.42f,.21f,2.75f,2.81f,{Material::TrimPaint,{2.62f,2.50f,2.32f}});
    }
    return layout;
}

} // namespace gen
