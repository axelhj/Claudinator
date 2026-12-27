#pragma once
#include "traffic/lanes.hpp"
#include "traffic/obstacle.hpp"
#include <algorithm>
#include <cmath>
#include <span>

namespace traffic {

// A motorway has two lanes per direction. The graph follows the outer one.
// Offset the path only on the straight part of a single uninterrupted lane.
class Passing {
    static constexpr double width=town::kHighwayLanes[1]-town::kHighwayLanes[0];
    static constexpr double change=52.;
    enum class Phase { Right, Passing, Returning };
    Phase phase_=Phase::Right;
    double start_=0.;
    float cooldown_=0.f;
    bool alongside_=false;
public:
    bool active() const { return phase_!=Phase::Right; }
    bool returning() const { return phase_==Phase::Returning; }
    double offset(double s) const {
        if(!active()) return 0.;
        const double t=glm::smoothstep(0.,change,s-start_);
        return width*(returning()?1.-t:t);
    }
    glm::dvec2 point(const Lane& lane,double s) const {
        const auto p=lane.point(s);
        if(!active()) return p;
        const auto d=lane.dir(s);
        return p+glm::dvec2(d.y,-d.x)*offset(s);
    }
    void reset() { phase_=Phase::Right; cooldown_=6.f; alongside_=false; }
    void assess(const Lane& lane,double s,std::span<const Obstacle> obstacles,int self,float dt) {
        if(!lane.motorway || lane.link) { if(active()) reset(); return; }
        if(returning()) { if(s-start_>=change) reset(); return; }
        const auto& car=obstacles[self];
        const auto p=lane.point(s),dir=lane.dir(s);
        const glm::vec2 f(dir),left(f.y,-f.x);
        const float speed=glm::dot(f,car.vel);
        const double remaining=lane.length()-s;
        if(!active()) {
            cooldown_-=dt;
            if(cooldown_>0 || speed<12.f || s<24. || remaining<300. ||
               glm::dot(car.forward,f)<.98f || std::abs(glm::dot(car.pos-glm::vec2(p),left))>1.f) return;
            // Do not start a pass on the approach to a bend or a ramp.
            for(double d=12.;d<=300.;d+=12.) if(glm::dot(dir,lane.dir(s+d))<.988) return;
        }
        bool clear=true,home=true;
        float nearest=1e6f,lead=0.f;
        for(int i=0;i<int(obstacles.size());++i) {
            const auto& o=obstacles[i];
            if(i==self || !sameLevel(car.y,o.y)) continue;
            const auto diff=o.pos-glm::vec2(p);
            const float along=glm::dot(diff,f);
            if(std::abs(along)>115.f || std::abs(glm::dot(left,diff))>18.f) continue;
            const float side=glm::dot(o.pos-glm::vec2(lane.point(s+along)),left);
            const float v=glm::dot(o.vel,f);
            const float margin=car.halfLength+o.halfLength;
            const float rear=margin+14.f+std::max(0.f,v-speed)*3.f;
            const float front=margin+24.f+std::max(0.f,speed-v)*2.f;
            if(std::abs(side-width)<o.halfWidth+1.25f && along>=-rear && along<=front+12.f)
                clear=false;
            if(std::abs(side)>o.halfWidth+1.25f) continue;
            if(along>=-rear && along<=front) home=false;
            if(active() && std::abs(along)<=margin+1.f) alongside_=true;
            if(along>0.f && along-margin<nearest) {
                nearest=along-margin;
                lead=o.halfWidth>.6f && glm::dot(f,o.forward)>.94f ? v : 0.f;
            }
        }
        if(!active()) {
            // Moving traffic only. Leave enough distance to change lanes
            // before closing the gap even if the lead vehicle is slower.
            if(clear && lead>5.f && speed-lead>2.f && nearest>10.f+2.f*(speed-lead) && nearest<43.f) {
                phase_=Phase::Passing;
                start_=s;
            }
        } else if(s-start_>=change && home && (alongside_ || remaining<140. || s-start_>220.)) {
            phase_=Phase::Returning;
            start_=s;
        }
    }
};
}
