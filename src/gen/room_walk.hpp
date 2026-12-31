#pragma once

#include "gen/interior.hpp"
#include "gen/office_roof.hpp"
#include "rng.hpp"

#include <algorithm>
#include <vector>

namespace gen::indoor {

inline bool contains(Footprint area,glm::vec2 at) {
    return glm::all(glm::greaterThanEqual(at,area.min)) && glm::all(glm::lessThanEqual(at,area.max));
}

// Rasterize one room, dwelling or public floor only when it becomes visible.
// Every obstacle covers at least one full cell after inflation, so a walk
// between adjacent samples cannot cross a thin partition or door frame.
class Walk {
public:
    Walk(const InteriorPlan& plan,int level,Footprint area,const InteriorLayout& layout,bool warehouse=false) {
        const auto size=area.size();
        pitch=std::max(.294f,std::max(size.x,size.y)/144.f);
        width=std::max(3,3+int(size.x/pitch));
        height=std::max(3,3+int(size.y/pitch));
        origin=area.centre()-.5f*pitch*glm::vec2(width-1,height-1);
        free.resize(width*height);
        const auto& f=plan.floors[level];
        const float base=level ? f.base : plan.door.y;
        for (int j=1;j<height-1;++j)
            std::fill_n(free.begin()+width*j+1,width-2,1);
        if (warehouse) {
            const auto& hall=*plan.hall;
            if (!hall.workshop) block(hallStairs(hall.bounds),.54f);
            // Keep each bank of machinery or racking clear out to the
            // yellow line at the end of the aisle.
            const auto b=hall.bounds.inset(.035f);
            const float end=std::min(b.max.y-3.2f,hall.opening.z-1.85f);
            const auto service=hallStairs(hall.bounds);
            for (float x=b.min.x+1.5f;x<b.max.x-1.f;x+=4.7f) {
                if (end<b.min.y+3.f || (!hall.workshop && x>service.min.x-2.f)) break;
                block({{x-.86f,b.min.y},{x+.86f,end+.22f}},.36f);
            }
            blockAt({hall.opening.x,hall.opening.z},1.42f);
            return;
        }
        // Narrow houses have one route between stair landings. Let
        // residents roam within their rooms and leave this route free.
        if (plan.use==InteriorUse::House && !plan.residentialBlock) {
            for (const auto& room:layout.rooms) {
                if (room.use!=RoomUse::Hall) continue;
                const auto x=room.bounds.centre().x;
                block({{x,room.bounds.min.y},{x,room.bounds.max.y}},.602f);
            }
        }
        if (plan.stairs) {
            block(*plan.stairs,.54f);
            const auto s=*plan.stairs;
            // Keep both landings free when entering from adjacent floors.
            block({{s.min.x,s.min.y-.93f},{s.max.x,s.max.y+(plan.switchback ? 0.f : .93f)}},.31f);
        }
        if (plan.shaft) {
            block(*plan.shaft,.53f);
            const auto at=plan.liftAt(level);
            blockAt({at.x,at.z},.98f);
            if (plan.facility==Facility::Headquarters && plan.stairs) {
                // Staff stay within their work areas. Keep both approaches
                // to the lift open even when a walker pauses near a visitor.
                if (!level) block({{at.x,at.z},{at.x,plan.door.z}},.68f);
                const auto x=plan.stairs->max.x+1.12f;
                block({{x,at.z},{at.x,at.z}},.68f);
                block({{x,plan.stairs->min.y-.96f},{x,at.z}},.68f);
            }
        }
        if (plan.atrium && level && level<plan.atriumStoreys) block(*plan.atrium,.47f);
        if (!level) plan.entrances([&](auto door,auto){ blockAt({door.x,door.z},1.74f); });
        for (const auto& part:layout.parts) {
            if (part.hi.y<=base+.113f || part.lo.y>=base+1.88f) continue;
            const auto lo=part.lo,hi=part.hi;
            block({{lo.x,lo.z},{hi.x,hi.z}},part.solid ? .326f : .289f);
        }
        for (const auto& tree:layout.trees) blockAt({tree.x,tree.z},.72f);
    }

    void blockAt(glm::vec2 p,float radius) { block({p,p},radius); }
    void reserve(const std::vector<glm::vec2>& path) {
        for (std::size_t i=1;i<path.size();++i) {
            const int n=std::max(1,int(std::ceil(glm::distance(path[i-1],path[i])/pitch)));
            for (int j=0;j<=n;++j) blockAt(glm::mix(path[i-1],path[i],float(j)/n),.84f);
        }
    }

    // Sample a starting point uniformly. Prefer a long stroll over a short
    // path if furniture has divided the room into several connected areas.
    std::vector<glm::vec2> route(Rng& random) const {
        std::vector<int> valid;
        for (int i=0;i<int(free.size());++i) if (free[i]) valid.push_back(i);
        if (valid.empty()) return {};
        std::vector<int> parent(free.size(),-1);
        std::vector<int> queue;
        std::vector<int> best;
        const int steps=std::max(6,int(random.uniform(5.f,12.f)/pitch));
        for (int attempt=0;attempt<7;++attempt) {
            const int start=random.pick(valid);
            parent[start]=start;
            queue.push_back(start);
            std::size_t first=0;
            int last=start;
            for (int step=0;step<steps && first<queue.size();++step) {
                const auto end=queue.size();
                last=queue[random.range(int(first),int(end)-1)];
                for (;first<end;++first) {
                    const int at=queue[first];
                    for (int next:{at-1,at+1,at-width,at+width}) {
                        if (parent[next]!=-1 || !free[next]) continue;
                        parent[next]=at;
                        queue.push_back(next);
                    }
                }
            }
            std::vector<int> path{last};
            while (last!=start) {
                last=parent[last];
                path.push_back(last);
            }
            if (path.size()>best.size()) best=std::move(path);
            if (best.size()>=std::size_t(std::min(steps,11))) break;
            for (int id:queue) parent[id]=-1;
            queue.clear();
        }
        if (best.size()<3) return {};
        std::vector<glm::vec2> result{point(best.front())};
        for (std::size_t i=0;i+1<best.size();) {
            std::size_t j=best.size()-1;
            while (j>i+1 && !straight(best[i],best[j])) --j;
            result.push_back(point(best[j]));
            i=j;
        }
        return result;
    }

private:
    int width{},height{};
    float pitch{};
    glm::vec2 origin{};
    std::vector<unsigned char> free;
    glm::vec2 point(int id) const { return origin+glm::vec2(id%width,id/width)*pitch; }

    void block(Footprint box,float radius) {
        const auto lo=glm::max(glm::ivec2(1),glm::ivec2(glm::ceil((box.min-radius-origin)/pitch)));
        const auto hi=glm::min(glm::ivec2(width-2,height-2),glm::ivec2(glm::floor((box.max+radius-origin)/pitch)));
        if (lo.x>hi.x) return;
        for (int z=lo.y;z<=hi.y;++z) std::fill_n(free.begin()+z*width+lo.x,1+hi.x-lo.x,0);
    }

    // A diagonal can replace a run of grid edges only when the corners
    // on either side are clear. A walker never cuts through a bed or wall.
    bool straight(int a,int b) const {
        const int dx=b%width-a%width,dz=b/width-a/width;
        const int steps=2*std::max(std::abs(dx),std::abs(dz));
        for (int i=1;i<steps;++i) {
            const int x=i*dx+steps*(a%width),z=i*dz+steps*(a/width);
            for (int u:{x/steps,(x+steps-1)/steps})
                for (int v:{z/steps,(z+steps-1)/steps}) if (!free[v*width+u]) return false;
        }
        return true;
    }
};
}
