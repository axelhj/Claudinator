#include "play.hpp"

#include <algorithm>
#include <cmath>

void Play::updateFlares(float dt) {
    const auto& land=plan_.island();
    const glm::vec3 wind(kWind.x,0.f,kWind.y);
    std::erase_if(flares_,[&](weapons::Flare& f) {
        for (double left=dt;left>0. && f.alive();) {
            const auto start=f.position;
            const double step=f.resting ? left : std::min(left,1./60.);
            f.advance(step,kWind);
            left-=step;
            if (!f.resting) {
                JPH::BodyID body;
                glm::dvec3 hit;
                bool solid=world_.sweepRound(start,f.position,{},body,hit);
                if (!solid) hit=f.position;
                const glm::dvec2 at(hit.x,hit.z);
                const double water=land.inlandWaterLevel(at).value_or(0.);
                // Terrain and water still stop a descending flare if the
                // player drove far enough away to drop its physics cell.
                if (hit.y<=water && land.ground(at)<water) {
                    particles_.splash({hit.x,water,hit.z},false);
                    return true;
                }
                if (!solid && !loaded(at)) {
                    const double ground=land.ground(at);
                    if (hit.y<=ground) { solid=true; hit.y=ground; }
                }
                // Crowns and shrubs have no solid collider. Sweep the
                // short luminous segment only up to the nearest wall.
                if (flareDry_) fires_.flame(start,hit,.09);
                if (solid) {
                    if (flareDry_) igniteNear(hit,.43f,false,true);
                    const auto dir=glm::normalize(f.velocity);
                    particles_.impact(hit,glm::vec3(dir),fx::Kind::Spark);
                    f.land(hit-.055*dir);
                    f.nextPuff=f.age;
                }
            }
            if (f.age>=f.nextPuff) {
                const auto speed=float(glm::length(f.velocity));
                particles_.trail(f.position,wind,.012f*speed);
                f.nextPuff=f.age+1./std::clamp(speed*1.35f,9.f,60.f);
            }
        }
        if (!f.alive()) return true;
        const float pulse=.93f+.07f*std::sin(float(f.age)*36.f);
        const float fade=float(glm::smoothstep(0.,2.,f.kLife-f.age));
        particles_.signal(f.position,float(f.age),fade*pulse);
        return false;
    });
}
