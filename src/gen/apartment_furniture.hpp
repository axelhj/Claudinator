#pragma once

#include "gen/apartment_rooms.hpp"

#include <optional>

namespace gen::apartments {

constexpr Surface oak{Material::TrimPaint,{.51f,.31f,.179f}};
constexpr Surface steel{Material::Aluminum,{.18f,.204f,.22f}};
constexpr Surface porcelain{Material::TrimPaint,{.91f,.92f,.91f}};
constexpr Surface paper{Material::TrimPaint,{.844f,.819f,.729f}};
constexpr Surface ink{Material::TrimPaint,{.053f,.069f,.079f}};
constexpr Surface brass{Material::Aluminum,{.713f,.5f,.183f}};

// Local axes on a wall. The origin is the centre of the back of a piece
// of furniture and positive depth points into the room.
struct Fixture {
    InteriorLayout& out;
    float floor;
    glm::vec2 origin,tangent,front;
    glm::vec2 at(float u,float d) const { return origin+tangent*u+front*d; }

    void box(float x,float z,float w,float d,float h0,float h1,Surface surface,bool solid=false) const {
        const auto centre=at(x,z),span=glm::abs(tangent)*w+glm::abs(front)*d;
        const auto a=centre-span,b=centre+span;
        out.parts.push_back({{a.x,floor+h0,a.y},{b.x,floor+h1,b.y},surface,solid});
    }
    void seat(float x,float z,float height,float facing=1.f) const {
        const auto p=at(x,z);
        out.seats.push_back({{p.x,floor+height,p.y},front*facing});
    }
    void plant(float u,float d,float base) const {
        box(u,d,.128f,.128f,base,base+.192f,porcelain);
        constexpr Surface leaf{Material::TrimPaint,{.156f,.354f,.111f}};
        for (auto k:{-1,0,1}) box(u+k*.072f,d+.035f*k,.084f,.076f,base+.19f,base+(k ? .367f : .52f),leaf);
    }
    void sofa(float width,Surface fabric) const {
        const float h=.5f*width;
        box(0,.381f,h,.381f,.092f,.345f,fabric,true);
        box(0,.105f,h,.105f,.345f,.927f,fabric,true);
        for (float s:{-1.f,1.f}) {
            box(s*(h-.078f),.47f,.078f,.288f,.34f,.66f,fabric,true);
            box(s*(h-.158f)*.5f,.505f,(h-.174f)*.5f,.284f,.344f,.442f,fabric,true);
            box(s*(h-.326f),.283f,.164f,.088f,.44f,.749f,{Material::Cloth,paper.tint});
            for (float z:{.11f,.685f}) box(s*(h-.12f),z,.041f,.041f,0,.098f,oak);
        }
        seat((h-.158f)*.5f,.507f,.442f);
    }
    void singleBed(Surface fabric) const {
        box(0,.115f,.51f,.115f,0,.97f,oak,true);
        box(0,1.108f,.5f,.88f,.075f,.322f,oak,true);
        box(0,1.108f,.484f,.875f,.322f,.517f,paper,true);
        box(0,.44f,.344f,.154f,.517f,.606f,{Material::Cloth,{.91f,.872f,.819f}});
        box(0,1.34f,.502f,.689f,.385f,.564f,fabric);
        box(0,.726f,.515f,.074f,.505f,.58f,{Material::Cloth,{.84f,.782f,.70f}});
        box(0,1.741f,.512f,.12f,.501f,.579f,fabric);
    }
    void galley(float width) const {
        const float h=width*.5f;
        box(0,.26f,h-.025f,.26f,.04f,.872f,oak,true);
        box(0,.28f,h,.28f,.872f,.941f,porcelain);
        const int slots=std::max(2,int(width/.512f));
        for (int i=0;i<slots;++i) {
            const float t=-h+(i+.5f)*width/slots;
            if (i==0) {
                box(t,.27f,.207f,.224f,.941f,.956f,ink);
                box(t,.525f,.198f,.023f,.137f,.716f,steel);
                box(t,.55f,.169f,.01f,.195f,.513f,ink);
                box(t,.583f,.18f,.04f,.596f,.628f,brass);
                continue;
            }
            box(t,.535f,.5f*width/slots-.017f,.018f,.098f,.845f,paper);
            box(t,.572f,.121f,.029f,.722f,.749f,steel);
        }
        const float sink=h-.303f;
        box(sink,.311f,.206f,.168f,.94f,.953f,steel);
        box(sink,.078f,.018f,.019f,.952f,1.176f,steel);
        box(sink,.148f,.017f,.08f,1.146f,1.182f,steel);
        if (width>1.61f) plant(0,.236f,.942f);
    }
    void dresser(float width,bool television) const {
        const float h=.5f*width;
        box(0,.196f,h,.196f,.034f,.707f,oak,true);
        box(0,.218f,h+.01f,.218f,.707f,.757f,paper);
        for (int i=0;i<3;++i) {
            const float y=.081f+i*.205f;
            box(0,.408f,h-.028f,.023f,y,y+.182f,oak);
            box(0,.443f,.152f,.019f,y+.073f,y+.102f,brass);
        }
        if (television) {
            box(0,.224f,.23f,.112f,.758f,.813f,steel);
            box(0,.224f,.078f,.035f,.81f,.963f,steel);
            box(0,.224f,h-.015f,.046f,.928f,1.64f,ink);
            box(0,.273f,h-.051f,.012f,.969f,1.602f,{Material::TrimPaint,{.094f,.177f,.204f}});
        } else plant(-h+.219f,.215f,.757f);
    }
    void desk(Surface fabric) const {
        box(0,.295f,.613f,.288f,.704f,.786f,oak,true);
        for (float s:{-1.f,1.f}) box(s*.526f,.295f,.05f,.254f,0,.704f,steel,true);
        box(0,.139f,.271f,.035f,.785f,1.226f,ink);
        box(0,.179f,.242f,.012f,.867f,1.199f,{Material::TrimPaint,{.61f,.765f,.786f}});
        box(0,.44f,.222f,.093f,.786f,.817f,steel);
        box(0,.95f,.229f,.229f,.394f,.464f,fabric,true);
        box(0,1.16f,.229f,.03f,.463f,.952f,fabric,true);
        box(0,.95f,.061f,.061f,0,.394f,steel);
        box(0,.95f,.212f,.214f,0,.043f,steel);
        seat(0,.941f,.464f,-1.f);
    }
    void breakfast(Surface fabric) const {
        box(0,.29f,.638f,.29f,.699f,.774f,oak,true);
        for (auto s:{-1.f,1.f}) {
            box(s*.586f,.288f,.041f,.252f,0,.699f,steel,true);
            box(s*.286f,.452f,.16f,.098f,.774f,.794f,paper);
            box(s*.286f,.86f,.186f,.177f,.376f,.451f,fabric,true);
            box(s*.286f,.86f,.061f,.061f,.037f,.376f,steel);
            box(s*.286f,.86f,.155f,.156f,0,.037f,steel);
            seat(s*.286f,.85f,.451f,-1.f);
        }
        plant(0,.162f,.775f);
    }
    void washroom() const {
        box(-.474f,.179f,.221f,.12f,0,.793f,porcelain,true);
        box(-.474f,.453f,.19f,.221f,0,.387f,porcelain,true);
        box(-.474f,.453f,.221f,.24f,.387f,.445f,paper);
        box(-.474f,.453f,.17f,.183f,.445f,.465f,steel);
        box(.326f,.25f,.353f,.25f,.019f,.86f,oak,true);
        box(.326f,.254f,.386f,.27f,.86f,.943f,porcelain);
        box(.326f,.299f,.253f,.175f,.943f,.965f,steel);
        box(.326f,.055f,.037f,.041f,.94f,1.16f,steel);
        box(.326f,.124f,.032f,.082f,1.125f,1.16f,steel);
    }
};

struct Furniture {
    InteriorLayout& out;
    float floor;
    Room room;
    std::vector<Footprint> taken;
    Rng r;

    std::optional<Fixture> place(float width,float depth) {
        const auto b=room.bounds.inset(.113f);
        const auto start=r.below(4);
        for (int i=0;i<4;++i) {
            const auto face=(i+start)%4;
            const bool along=face%2;
            const float span=along ? b.size().y : b.size().x;
            const float reach=along ? b.size().x : b.size().y;
            if (span<width || reach<depth) continue;
            const float sign=face<2 ? 1.f : -1.f;
            const auto direction=along ? glm::vec2(sign,0) : glm::vec2(0,sign);
            const auto axis=glm::vec2(direction.y,-direction.x);
            for (float bias:{0.f,-.5f,.5f,-.265f,.265f}) {
                const auto foot=b.centre()-direction*(reach*.5f)+axis*((span-width)*bias);
                const auto mid=foot+direction*(depth*.5f);
                const auto extent=(glm::abs(axis)*width+glm::abs(direction)*depth)*.5f;
                const Footprint bounds{mid-extent,mid+extent};
                if (std::any_of(taken.begin(),taken.end(),[&](auto other){return Rooms::intersects(bounds,other);})) continue;
                taken.push_back(bounds.inset(-.057f));
                return Fixture{out,floor,foot,axis,direction};
            }
        }
        return {};
    }
    void furnish(int rooms) {
        constexpr glm::vec3 colors[]={{.146f,.32f,.362f},{.48f,.232f,.133f},{.292f,.346f,.462f},
                                       {.297f,.385f,.238f},{.328f,.167f,.214f}};
        const Surface fabric{Material::Cloth,r.pick(colors)};
        const auto sofa=[&] {
            for (float w:{2.13f,1.666f,1.391f}) if (auto t=place(w,.803f)) {t->sofa(w,fabric); return;}
        };
        const auto galley=[&] {
            for (float w:{2.36f,1.741f,1.142f}) if (auto t=place(w,.601f)) {t->galley(w); return;}
        };
        switch (room.use) {
        case RoomUse::Living:
            sofa();
            if (rooms<=2) galley();
            if (auto t=place(1.37f,.482f)) t->dresser(1.34f,true);
            if (rooms==1) if (auto t=place(1.07f,2.01f)) t->singleBed(fabric);
            break;
        case RoomUse::Kitchen:
            galley();
            if (auto t=place(1.31f,1.163f)) t->breakfast(fabric);
            break;
        case RoomUse::Bedroom:
            if (auto t=place(1.06f,2.01f)) t->singleBed(fabric);
            if (auto t=place(.931f,.473f)) t->dresser(.91f,false);
            break;
        case RoomUse::Bathroom:
            if (auto t=place(1.501f,.745f)) t->washroom();
            break;
        case RoomUse::Work:
            if (auto t=place(1.305f,1.26f)) t->desk(fabric);
            if (auto t=place(.931f,.473f)) t->dresser(.91f,false);
            break;
        default: break;
        }
    }
};

}
