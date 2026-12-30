#include "traffic/traffic.hpp"

#include "rng.hpp"
#include "spawn_view.hpp"

#include <algorithm>

namespace traffic {

void Traffic::setDensity(int percent) {
    const int next=std::clamp(percent,2,600);
    if (next==density_) return;
    if (next<density_) thinning_=true;
    density_=next;
}

int Traffic::target(grid::CellCoord cell) const {
    const int local=lanes_ ? lanes_->carsAt(cell) : -1;
    const int scaled=(local<0 ? kCars : std::min(local,kCars))*density_;
    if (scaled%100==0) return scaled/100;
    // Keep fractional targets stable as the camera moves. At 2 percent
    // some cells have one car, some none, in proportion to local demand.
    const int sample=int(rng::hash(seed_,0xD391,cell.x,cell.z)%100);
    return scaled/100 + (sample<scaled%100);
}

void Traffic::thin(glm::vec3 player,const SpawnView& view) {
    const int goal=target(grid::cellAt(player.x,player.z));
    int excess=count()-goal;
    int allowance=3;
    std::erase_if(cars_,[&](const Car& c) {
        if (excess<=0 || !allowance || c.chaser || c.hostileDriver>=0 || c.burning>0.f || c.wrecked>0.f)
            return false;
        const auto p=c.vehicle->position();
        if (glm::distance(p,player)<kSpawnNear || !view.hidden(p,6.f)) return false;
        if (auto* trailer=c.vehicle->trailer())
            if (!view.hidden(trailer->position(),10.f)) return false;
        std::erase_if(held_,[&](const auto& entry){ return entry.second==c.id; });
        --excess;
        --allowance;
        return true;
    });
    thinning_=excess>0;
}

} // namespace traffic
