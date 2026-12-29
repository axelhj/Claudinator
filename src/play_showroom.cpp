#include "play.hpp"
#include "gen/showroom.hpp"

// Cell damage is also the source of truth when the physics ring reloads.
void Play::syncGlass(Cell& cell) {
    const auto* damage=fires_.changes(cell.cell);
    const auto& b=cell.buildings[cell.showroom];
    for (int i:{0,1}) {
        auto& id=cell.glass[i];
        if (id.IsInvalid() || !gen::missingPane(damage,b,i)) continue;
        world_.remove({id});
        std::erase(cell.bodies,id);
        std::erase(cell.extras[cell.showroom],id);
        id=JPH::BodyID();
    }
}

bool Play::breakGlass(glm::dvec3 at,glm::vec3 direction,JPH::BodyID hit,float blast,const phys::Vehicle* car) {
    if (car && glm::dot(direction,direction)<.25f) return false;
    bool broken=false;
    for (auto& [key,cell]:cells_) {
        if (cell.showroom<0 || cell.buildingBodies[cell.showroom].empty()) continue;
        const auto& b=cell.buildings[cell.showroom];
        const auto origin=grid::cellOrigin(cell.cell)+glm::dvec2(b.centre);
        const glm::dvec3 right(b.forward.y,0,-b.forward.x),front(b.forward.x,0,b.forward.y);
        for (int i:{0,1}) {
            if (cell.glass[i].IsInvalid()) continue;
            const auto local=gen::paneCentre(b,i);
            const auto centre=glm::dvec3(origin.x,b.base+local.y,origin.y)+right*double(local.x)+front*double(local.z);
            const auto d=at-centre;
            const glm::dvec3 q(glm::dot(right,d),d.y,glm::dot(front,d));
            const glm::dvec3 half(gen::kPaneHalf,local.y,.04);
            auto impact=glm::clamp(q,-half,half);
            if (car) {
                // Test the swept footprint before Jolt treats the display as a rigid wall.
                const auto f=glm::dvec3(car->body(1.f)[2]);
                const auto h=car->spec().half;
                const double c=std::abs(glm::dot(f,front)),s=std::abs(glm::dot(f,right));
                const auto velocity=glm::dvec3(direction);
                const double closing=glm::dot(velocity,front);
                if (q.z*closing>=0. || q.y>half.y || q.y+2*h.y< -half.y ||
                    std::abs(q.z)>c*h.z+s*h.x+half.z+.08+std::abs(closing)*phys::World::kStep ||
                    std::abs(q.x)>half.x+c*h.x+s*h.z) continue;
                impact.y=glm::clamp(q.y+h.y,-half.y,half.y);
            } else if (blast>0.f) {
                if (glm::distance(q,impact)>blast) continue;
            } else if (cell.glass[i]!=hit) continue;
            const auto point=centre+right*impact.x+front*impact.z+glm::dvec3(0,impact.y,0);
            const auto dir=blast>0.f ? glm::vec3(q.z>0. ? -front : front) : glm::normalize(direction);
            particles_.shatterPane(centre,right,glm::vec2(half),point,car ? direction : dir*(blast>0.f ? 15.f : 4.f));
            fires_.breakDisplay(cell.cell,i);
            syncGlass(cell);
            broken=true;
        }
    }
    return broken;
}
