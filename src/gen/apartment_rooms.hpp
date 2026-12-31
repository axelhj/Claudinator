#pragma once

#include "gen/apartment_plan.hpp"
#include "gen/interior.hpp"

#include <array>

namespace gen::apartments {

// A room is measured between wall centres. The clear floor is inset from
// these lines when the furniture is installed.
struct Room {
    RoomUse use;
    Footprint bounds;
};

struct Partition {
    bool alongZ;
    float at,a,b;
    std::array<float,3> doors{};
    int count=0;

    static constexpr float opening=.582f;
    glm::vec2 point(float d) const { return alongZ ? glm::vec2(at,d) : glm::vec2(d,at); }
    glm::vec2 normal() const { return alongZ ? glm::vec2(1,0) : glm::vec2(0,1); }
};

struct Rooms {
    std::vector<Room> rooms;
    std::vector<Partition> walls;

    static bool intersects(Footprint a,Footprint b) {
        return glm::all(glm::lessThan(a.min,b.max)) && glm::all(glm::lessThan(b.min,a.max));
    }

    Rooms(Suite suite,std::uint64_t seed) {
        if (suite.longitudinal) {
            suite.side=suite.entry<suite.bounds.centre().y ? 1.f : -1.f;
            const auto transpose=[](glm::vec2& v){std::swap(v.x,v.y);};
            transpose(suite.bounds.min);
            transpose(suite.bounds.max);
            cut(suite,seed);
            for (auto& room:rooms) {
                transpose(room.bounds.min);
                transpose(room.bounds.max);
            }
            for (auto& wall:walls) wall.alongZ=!wall.alongZ;
        } else cut(suite,seed);
    }

    // Work in metres from the public hall, rotated when the plan
    // follows the length of the facade instead.
    void cut(const Suite& suite,std::uint64_t seed) {
        const auto size=suite.bounds.size();
        const float width=size.x,depth=size.y,z=suite.bounds.min.y;
        const auto x=[&](float u){return suite.inner()+suite.side*u;};
        const auto room=[&](RoomUse use,float a,float b,float c,float d) {
            const auto lo=glm::vec2(x(a),z+b),hi=glm::vec2(x(c),z+d);
            rooms.push_back({use,{glm::min(lo,hi),glm::max(lo,hi)}});
        };
        const auto horizontal=[&](float a,float b,float v,float u) {
            walls.push_back({false,z+v,std::min(x(a),x(b)),std::max(x(a),x(b)),{x(u)},1});
        };
        const auto vertical=[&](float u,float v) {
            walls.push_back({true,x(u),z,z+depth,{z+v},1});
        };

        // Studios combine kitchen, sleeping and sitting areas. Short
        // apartments with a long frontage get bedrooms at the ends.
        if (suite.rooms==1) {
            room(RoomUse::Living,0,0,width,depth);
            return;
        }
        Rng r(seed);
        bool flip=r.chance(.5f);
        if (width<6.16f) {
            const float length=std::clamp(depth*.345f,2.69f,3.8f);
            if (suite.rooms==2 && suite.entry-z<length+.868f) flip=false;
            if (suite.rooms==2 && z+depth-suite.entry<length+.868f) flip=true;
            const float rear=suite.rooms==3 || flip ? length : 0.f;
            const float front=suite.rooms==3 || !flip ? depth-length : depth;
            room(RoomUse::Living,0,rear,width,front);
            if (rear>0) {
                horizontal(0,width,rear,width*.5f);
                room(suite.rooms==3 && !flip ? RoomUse::Kitchen : RoomUse::Bedroom,0,0,width,rear);
            }
            if (front<depth) {
                horizontal(0,width,front,width*.5f);
                room(suite.rooms==3 && flip ? RoomUse::Kitchen : RoomUse::Bedroom,0,front,width,depth);
            }
            return;
        }
        if (suite.rooms==2) {
            const float u=std::clamp(width*r.uniform(.48f,.6f),3.14f,width-2.91f);
            room(RoomUse::Living,0,0,u,depth);
            room(RoomUse::Bedroom,u,0,width,depth);
            vertical(u,depth*(flip ? .33f : .67f));
            return;
        }
        if (suite.rooms==3) {
            const float u=std::clamp(width*r.uniform(.43f,.57f),3.14f,width-2.91f);
            const float v=std::clamp(depth*r.uniform(.44f,.56f),2.69f,depth-2.69f);
            room(RoomUse::Living,0,0,u,depth);
            room(flip ? RoomUse::Kitchen : RoomUse::Bedroom,u,0,width,v);
            room(flip ? RoomUse::Bedroom : RoomUse::Kitchen,u,v,width,depth);
            walls.push_back({true,x(u),z,z+depth,{z+v*.5f,z+.5f*(v+depth)},2});
            walls.push_back({false,z+v,std::min(x(u),x(width)),std::max(x(u),x(width))});
            return;
        }

        // Family homes have a living room at the entrance and a private
        // hall. No bedroom is on the path into a different room.
        constexpr float half=.703f;
        const auto pairs=suite.rooms/2;
        const auto margin=std::min(width-2.8f*pairs,5.1f);
        const auto u=std::min(margin,r.uniform(3.69f,4.52f));
        const float v=depth*.5f;
        room(RoomUse::Living,0,0,u,depth);
        vertical(u,v);
        int sequence=0;
        for (const bool upper:{flip,!flip}) {
            const auto count=upper==flip ? pairs : suite.rooms-pairs-1;
            const float line=v+(upper ? half : -half),a=upper ? line : 0.f,b=upper ? depth : line;
            Partition side{false,z+line,std::min(x(u),x(width)),std::max(x(u),x(width))};
            for (int j=0;j<count;++j) {
                const auto near=u+(width-u)*float(j)/count,far=u+(width-u)*float(j+1)/count;
                const auto use=sequence==0 ? RoomUse::Kitchen :
                    sequence==2 ? RoomUse::Bathroom :
                    sequence==4 ? RoomUse::Work : RoomUse::Bedroom;
                ++sequence;
                room(use,near,a,far,b);
                side.doors[side.count++]=x((near+far)*.5f);
                if (j) walls.push_back({true,x(near),z+a,z+b});
            }
            std::sort(side.doors.begin(),side.doors.begin()+side.count);
            walls.push_back(side);
        }
    }

    // Furniture cannot touch the walk from any door to the middle of
    // the room. Include the apartment entrance, which belongs to the hall.
    std::vector<Footprint> passages(const Room& room,glm::vec2 entrance) const {
        std::vector<Footprint> out;
        const auto reserve=[&](glm::vec2 door) {
            const auto& b=room.bounds;
            if (glm::any(glm::lessThan(door,b.min-.02f)) || glm::any(glm::greaterThan(door,b.max+.02f))) return;
            const auto mid=b.centre();
            auto turn=mid;
            if (std::abs(door.x-mid.x)>.5f*b.size().x-.031f) turn.y=door.y;
            else turn.x=door.x;
            for (auto end:{door,mid}) out.push_back({glm::min(end,turn)-.493f,glm::max(end,turn)+.493f});
        };
        reserve(entrance);
        for (const auto& wall:walls)
            for (int i=0;i<wall.count;++i) reserve(wall.point(wall.doors[i]));
        return out;
    }
};

}
