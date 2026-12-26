#pragma once
#include "gen/interior.hpp"

namespace gen {

// Grand residences have a stair gallery with suites on either side. Each
// pair of rooms opens onto the gallery through its own short passage.
inline bool hasGallery(const InteriorPlan& plan) {
    return plan.use==InteriorUse::House && plan.floors.front().bounds.size().x>45.f;
}

template<class Add>
void galleryFinish(float centre, float side, float z, float pitch, float y, float top, Add add) {
    constexpr Surface walnut{Material::TrimPaint,{.23f,.112f,.054f}};
    constexpr Surface gilt{Material::TrimPaint,{.88f,.58f,.26f}};
    constexpr Surface cushion{Material::Cloth,{.08f,.30f,.29f}};
    const auto box=[&](float a,float b,float low,float high,float left,float right,Surface s,bool solid=false) {
        const float x=centre+side*(3.5f-a), x1=centre+side*(3.5f-b);
        add({std::min(x,x1),y+low,z+left},{std::max(x,x1),y+high,z+right},s,solid);
    };
    const float end=pitch*.74f;
    for (const auto& range : {glm::vec2(.01f,end-.57f),glm::vec2(end+.57f,pitch-.01f)}) {
        box(.05f,.09f,.02f,.78f,range.x,range.y,walnut);
        box(.08f,.14f,.78f,.84f,range.x,range.y,walnut);
        box(.09f,.115f,.68f,.71f,range.x,range.y,gilt);
    }
    box(.05f,.19f,top-y-.15f,top-y-.02f,.01f,pitch-.01f,walnut);
    const float at=.36f*pitch;
    box(.06f,.15f,1.12f,2.24f,at-1.04f,at+1.04f,walnut);
    box(.14f,.17f,1.18f,2.18f,at-.98f,at+.98f,gilt);
    box(.16f,.19f,1.22f,2.14f,at-.94f,at+.94f,{Material::TrimPaint,{.38f,.62f,.72f}});
    box(.18f,.21f,1.22f,1.55f,at-.94f,at+.94f,cushion);
    for (float end : {-1.f,1.f}) {
        const float lamp=at+1.65f*end, foot=at+.83f*end;
        box(.06f,.32f,1.5f,1.6f,lamp-.05f,lamp+.05f,gilt);
        box(.16f,.39f,1.6f,1.94f,lamp-.13f,lamp+.13f,{Material::TrimPaint,{2.1f,1.7f,.98f}});
        box(.19f,.67f,0.f,.37f,foot-.045f,foot+.045f,walnut,true);
    }
    box(.14f,.72f,.365f,.52f,at-.97f,at+.97f,cushion,true);
}

template<class Wall, class Door, class Furnish, class Add>
void estateRooms(const InteriorPlan& plan, int index, Footprint shell, float y, float top,
                 Wall wall, Door door, Furnish furnish, Add add) {
    const float centre=plan.door.x;
    const auto b=shell.inset(.1f);
    const int bays=index ? 4 : 3;
    const float pitch=b.size().y/bays;
    for (int i=0; i<bays; ++i) {
        const float z0=b.min.y+i*pitch, z1=z0+pitch, entry=z0+.74f*pitch;
        furnish(RoomUse::Hall,{{centre-3.5f,z0},{centre+3.5f,z1}});
        for (const float side : {-1.f,1.f}) {
            galleryFinish(centre,side,z0,pitch,y,top,add);
            const float edge=side<0 ? b.min.x : b.max.x;
            const float hall=centre+side*3.5f;
            const float join=glm::mix(hall,edge,.49f);
            if (i) wall({std::min(hall,edge),y,z0-.06f},{std::max(hall,edge),top,z0+.06f});
            for (float x : {hall,join}) {
                wall({x-.06f,y,z0+.06f},{x+.06f,top,entry-.52f});
                wall({x-.06f,y,entry+.52f},{x+.06f,top,z1-.06f});
                door(x,entry);
            }
            const auto room = [&](float a, float b, RoomUse use) {
                furnish(use,{{std::min(a,b)+.1f,z0+.1f},{std::max(a,b)-.1f,z1-.1f}});
            };
            const bool dining=!index && i==0 && side<0;
            room(hall,join,dining ? RoomUse::Meeting : index && i%2 ? RoomUse::Bedroom : RoomUse::Living);
            room(join,edge,dining ? RoomUse::Kitchen : index || i==0 ? RoomUse::Bedroom :
                           i==1 ? RoomUse::Meeting : RoomUse::Living);
        }
    }
}

} // namespace gen
