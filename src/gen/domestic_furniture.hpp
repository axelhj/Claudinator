#pragma once

#include "gen/interior.hpp"
#include "gen/historic_stock.hpp"
#include "rng.hpp"

namespace gen::fitout {

inline constexpr Surface plaster{Material::TrimPaint, {.73f, .70f, .64f}};
inline constexpr Surface wood{Material::TrimPaint, {.29f, .19f, .12f}};
inline constexpr Surface frame{Material::TrimPaint, {.24f, .26f, .28f}};

inline bool shopHouse(const InteriorPlan& p) {
    return p.use==InteriorUse::Shop && stone::historic::shopFacade(p.floors.front().facade);
}

template<class Add>
void furnish(InteriorLayout& out,const InteriorPlan& p,const Footprint& b,float y,bool dwelling,Rng& r,
             const Add& add,RoomUse use,Footprint room) {
    if (glm::any(glm::lessThan(room.size(), glm::vec2(1.35f)))) return;
    out.rooms.push_back({use, room});
    const float side = room.centre().x < b.centre().x ? 1.f : -1.f;
    const float edge = side > 0 ? room.min.x : room.max.x;
    const auto box = [&](float u, float v, float w, float d, float low, float high, Surface s, bool solid = false) {
        const float x = edge + side * u, z = room.min.y + v;
        if (u < w || v < d || u + w > room.size().x || v + d > room.size().y) return false;
        const auto before = out.parts.size();
        add({x - w, y + low, z - d}, {x + w, y + high, z + d}, s, solid);
        return out.parts.size() != before;
    };
    const auto seat = [&](float u,float v,float height,glm::vec2 facing) {
        out.seats.push_back({{edge+side*u,y+height,room.min.y+v},facing});
    };
    const float width = room.size().x, depth = room.size().y, mid = depth * .5f;
    const Surface fabric{Material::Cloth, r.chance(.5f) ? glm::vec3(.16f,.34f,.37f) : glm::vec3(.55f,.26f,.13f)};
    const Surface oak{Material::TrimPaint, {.55f,.34f,.18f}};
    const Surface dark{Material::TrimPaint, {.055f,.065f,.08f}};
    const auto plant = [&](float u, float v, float h) {
        if (!box(u,v,.16f,.16f,h,h+.31f,oak)) return;
        for (float dx : {-.12f,0.f,.12f})
            box(u+dx,v,.09f,.12f,h+.29f,h+(dx == 0 ? .89f : .65f),{Material::TrimPaint,{.12f,.32f,.11f}});
    };
    const auto table = [&](float u, float v, float w, float d, float h) {
        if (!box(u,v,w,d,h-.08f,h,oak,true)) return false;
        for (float dx : {w-.07f,.07f-w})
            for (float dz : {d-.07f,.07f-d}) box(u+dx,v+dz,.04f,.04f,0,h-.08f,wood,true);
        return true;
    };
    if (use == RoomUse::Living) {
        const float size = std::min(.99f,mid-.08f);
        if (box(.62f,mid,.51f,size,.08f,.48f,fabric,true)) {
            seat(.751f,mid,.48f,{side,0});
            box(.22f,mid,.11f,size,.48f,.94f,fabric,true);
            for (float end : {mid-size+.11f,mid+size-.11f})
                box(.69f,end,.42f,.11f,.48f,.68f,fabric);
            for (float v : {mid-.35f,mid+.35f}) box(.38f,v,.09f,.25f,.48f,.82f,plaster);
            box(1.66f,mid,1.08f,size+.24f,.004f,.024f,wood);
            if (box(1.66f,mid,1.f,size+.16f,.024f,.041f,fabric))
                for (float end : {mid-size,mid+size}) box(1.66f,end,.98f,.026f,.041f,.056f,plaster);
            if (width > 3.05f) table(1.73f,mid,.31f,.62f,.47f);
            if (width > 4.65f && box(3.43f,mid,.24f,.84f,0,.49f,wood,true))
                box(3.43f,mid,.055f,.66f,.49f,1.33f,dark);
        }
        if (depth > 2.85f) plant(.37f,.39f,0);
        if (depth > 4.1f && table(.52f,depth-.53f,.36f,.34f,.55f)) {
            box(.52f,depth-.53f,.04f,.04f,.55f,.96f,frame);
            box(.52f,depth-.53f,.2f,.19f,.96f,1.23f,plaster);
        }
    } else if (use == RoomUse::Hall && dwelling) {
        const float length = std::min(depth*.28f,2.4f);
        if (box(width*.5f,mid,.49f,length,.002f,.021f,fabric)) {
            for (float end : {mid-length+.1f,mid+length-.1f})
                box(width*.5f,end,.49f,.034f,.021f,.037f,plaster);
        }
    } else if (use == RoomUse::Bedroom) {
        const float w = std::min(.76f,mid-.07f);
        if (box(1.09f,mid,1.f,w,.08f,.41f,wood,true)) {
            box(1.09f,mid,1.f,w,.41f,.59f,plaster);
            box(1.41f,mid,.68f,w,.59f,.65f,fabric);
            box(.46f,mid,.23f,w-.14f,.59f,.72f,plaster);
            box(.14f,mid,.06f,w,.41f,.93f,wood);
            if (depth > 3.1f) table(.41f,mid-1.18f,.31f,.3f,.62f);
            if (depth > 3.8f) box(.84f,depth-.38f,.76f,.3f,0,2.01f,oak,true);
        }
    } else if (use == RoomUse::Kitchen || use == RoomUse::Stock) {
        const int units = int((depth-.14f)/.65f);
        for (int i = 0; i < units; ++i) {
            const float v = .4f + .65f*i;
            if (i == 0 && units >= 4) {
                if (box(.39f,v,.34f,.32f,0,1.87f,plaster,true))
                    box(.75f,v-.21f,.025f,.025f,.75f,1.44f,frame);
                continue;
            }
            if (!box(.37f,v,.31f,.32f,0,.87f,oak,true)) continue;
            box(.38f,v,.34f,.325f,.87f,.95f,plaster);
            box(.69f,v,.015f,.298f,.16f,.66f,wood);
            box(.69f,v,.015f,.298f,.69f,.845f,wood);
            box(.714f,v,.02f,.13f,.74f,.77f,frame);
            if (i == 1) {
                box(.38f,v,.21f,.24f,.95f,.98f,frame);
                box(.17f,v,.025f,.025f,.98f,1.19f,frame);
                box(.24f,v,.1f,.025f,1.18f,1.22f,frame);
            } else if (i == 2) {
                for (float du : {.24f,.51f}) for (float dv : {-.14f,.14f})
                    box(du,v+dv,.09f,.09f,.95f,.97f,dark);
                box(.71f,v,.02f,.25f,.26f,.68f,dark);
                box(.735f,v,.016f,.2f,.56f,.6f,frame);
            } else if (i == 3) plant(.36f,v,.95f);
        }
        if (width > 3.4f && depth > 3.3f && r.chance(.6f))
            box(1.38f,.4f,.63f,.32f,0,.95f,oak,true);
        if (width > 4.2f && depth > 3.7f && table(2.42f,mid,.52f,.68f,.78f))
            for (float dz : {-1.f,1.f}) {
                const float v=mid+.98f*dz;
                if (box(2.42f,v,.24f,.22f,0,.44f,fabric,true)) seat(2.42f,v,.44f,{0,-dz});
            }
    } else if (use == RoomUse::Work || use == RoomUse::Sales) {
        const float pitch = r.uniform(3.2f,4.6f);
        const int rows = std::clamp(int(depth/4.f),1,4);
        const bool screens = r.chance(.5f);
        for (int row = 0; row < rows; ++row) {
            const float v = depth*(row+.5f)/rows;
            for (float u = 1.27f; u < width-.92f; u += pitch) {
                if (!table(u,v,.86f,.45f,.79f)) continue;
                if (use == RoomUse::Sales) {
                    if (shopHouse(p)) {
                        stone::historic::displayStock(stone::historic::trade(p.seed),box,u,v,r);
                        continue;
                    }
                    const Surface covers[] = {fabric, plaster, dark, {Material::TrimPaint,{.22f,.36f,.25f}}};
                    for (int j = -2; j <= 2; ++j) {
                        const float a = u + .3f*j;
                        const auto& cover = covers[r.below(4)];
                        const float h = r.uniform(.97f,1.23f);
                        box(a,v-.13f,.13f,.15f,.79f,h,cover);
                        box(a,v-.13f,.135f,.16f,h-.11f,h-.06f,plaster);
                        const int stack = r.range(1,3);
                        for (int k = 0; k < stack; ++k)
                            box(a,v+.23f,.13f,.14f,.79f+k*.061f,.85f+k*.061f,covers[r.below(4)]);
                    }
                    continue;
                }
                box(u,v-.19f,.07f,.06f,.79f,.99f,frame);
                box(u,v-.19f,.33f,.04f,.98f,1.37f,dark);
                box(u,v+.16f,.23f,.09f,.79f,.82f,frame);
                box(u+.58f,v,.15f,.19f,.79f,.84f,plaster);
                if (box(u, v + .76f, .28f, .23f, .33f, .44f, fabric, true)) {
                    seat(u,v+.76f,.44f,{0,-1});
                    box(u, v + .98f, .28f, .055f, .44f, .92f, fabric, true);
                    box(u, v + .76f, .046f, .046f, 0, .33f, dark);
                    box(u, v + .76f, .24f, .19f, 0, .055f, frame);
                }
                if (screens) box(u-.92f,v,.04f,.7f,0,1.35f,frame,true);
            }
        }
    } else if (use == RoomUse::Meeting) {
        const float length = std::min(1.52f, width*.5f-.25f);
        if (depth > 2.6f && table(width*.5f,mid,length,.65f,.78f)) {
            const bool dining = dwelling;
            if (dining) {
                box(width*.5f,mid,length,.18f,.78f,.796f,fabric);
                box(width*.5f,mid,.13f,.13f,.796f,.92f,plaster);
                for (int j = -1; j <= 1; ++j) {
                    const float x = width*.5f+j*.08f, h = j == 0 ? 1.24f : 1.16f;
                    box(x,mid,.014f,.014f,.92f,h,{Material::TrimPaint,{.17f,.36f,.12f}});
                    box(x,mid,.049f,.052f,h,h+.09f,{Material::Cloth,{.91f,.52f,.18f}});
                }
            }
            const int n = length > 1.22f ? 3 : 2;
            for (int j = 0; j < n; ++j) for (float dz : {-1.f,1.f}) {
                const float u = width*.5f + ((j+.5f)*2.f/n-1.f)*length;
                if (!box(u,mid+dz,.235f,.225f,.37f,.46f,fabric,true)) continue;
                seat(u,mid+dz,.46f,{0,-dz});
                box(u,mid+dz*1.19f,.235f,.035f,.46f,.94f,fabric,true);
                for (float dx : {-.18f,.18f}) for (float z : {-.17f,.17f})
                    box(u+dx,mid+dz+z,.031f,.031f,0,.37f,wood);
                if (dining) box(u,mid+.42f*dz,.21f,.16f,.78f,.797f,plaster);
                else box(u,mid+.41f*dz,.14f,.095f,.78f,.81f,dark);
            }
        }
        plant(.45f,.46f,0);
    }
}
}
