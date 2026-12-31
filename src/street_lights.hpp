#pragma once

#include "facade_light.hpp"
#include "grid.hpp"
#include "fx/particles.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace lighting {
// The closest lamps follow the camera, not its heading. Select a spare
// beyond the budget and fade down before it takes the last slot. A rapid
// turn or a cell rebase must not switch lights at the edge of the screen.
class StreetLights {
public:
    static constexpr int limit=20;
    static constexpr float reach=94.f;

    void add(glm::vec4 light,glm::vec3 eye) {
        const auto d=glm::vec3(light)-eye;
        const float distance=glm::dot(d,d);
        if (distance>=reach*reach || !(light.w>0)) return;
        int n=size_;
        if (n>limit) {
            if (distance>=near_[limit].distance) return;
            n=limit;
        } else ++size_;
        while (n && near_[n-1].distance>distance) {
            near_[n]=near_[n-1];
            --n;
        }
        near_[n]={distance,light};
    }

    // The daylight block is updated once per frame. Fires have priority.
    // Share unused vec4s from the end of the block without increasing the
    // memory traffic of any draw call, including on daytime flyovers.
    void pack(fire::FacadeBlock& block) const {
        const int slots=4*(fire::FacadeBlock::limit-int(block.header.x));
        const int count=std::min({size_,slots,limit});
        block.header.y=float(count);
        block.header.z=size_>count ? near_[count].distance : reach*reach;
        for (int i=0;i<count;++i) {
            auto& dst=block.patches[fire::FacadeBlock::limit-1-i/4];
            const auto v=near_[i].light;
            switch (i%4) {
                case 0: dst.span=v; break;
                case 1: dst.frame=v; break;
                case 2: dst.bounds=v; break;
                default: dst.centre=v; break;
            }
        }
    }

private:
    struct Candidate { float distance; glm::vec4 light; };
    std::array<Candidate,limit+1> near_{};
    int size_=0;
};

// Four spare vec4s after the facade and street records can light
// nearby surfaces. Replayed frames use the same recorded particles.
inline void signals(fire::FacadeBlock& block,std::span<const fx::Particle> particles,
                    glm::dvec3 origin,glm::vec3 eye,std::span<const glm::dvec4> beacons={}) {
    const auto row=int(block.header.x);
    if (4*(fire::FacadeBlock::limit-row)-int(block.header.y)<4) return;
    auto& p=block.patches[row];
    const auto append=[&](glm::vec4 light) {
        switch (int(block.header.w++)) {
        case 0:p.centre=light; break;
        case 1:p.bounds=light; break;
        case 2:p.frame=light; break;
        default:p.span=light; break;
        }
        return block.header.w>=4.f;
    };
    for (auto it=particles.rbegin();it!=particles.rend();++it) {
        if (it->kind!=fx::Kind::Signal) continue;
        const auto at=glm::vec3(it->pos-origin);
        const float strength=it->shade*(1.f-glm::smoothstep(165.f,220.f,glm::distance(at,eye)));
        if (strength<=0.f) continue;
        if (append({at,strength})) return;
    }
    // A negative fourth component selects the active side of a light bar.
    // Flares keep priority when all four locations are in use.
    for (const auto& bar:beacons) {
        const auto at=glm::vec3(glm::dvec3(bar)-origin);
        if (append({at,float(bar.w)})) return;
    }
}

template<typename Cells>
void streetLights(fire::FacadeBlock& block,const Cells& cells,glm::dvec3 origin,glm::vec3 eye) {
    StreetLights nearest;
    constexpr auto radius=float(grid::kCellSize)*.5f;
    for (const auto& entry:cells) {
        const auto& cell=entry.second;
        if (cell.lamps.empty()) continue;
        const glm::vec3 offset(cell.origin-origin);
        const auto d=glm::abs(glm::vec2(offset.x-eye.x,offset.z-eye.z)+radius);
        if (std::max(d.x,d.y)>radius+StreetLights::reach+80.f) continue;
        for (auto lamp:cell.lamps) nearest.add(lamp+glm::vec4(offset,0),eye);
    }
    nearest.pack(block);
}
}
