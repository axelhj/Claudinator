#include "play.hpp"
#include "anim/air_water_pose.hpp"
#include "parachute_draw.hpp"
#include "swimming.hpp"

#include <glm/gtc/matrix_transform.hpp>

void Play::eject(const phys::Aircraft& plane,glm::dvec3 door) {
    const bool fighter=plane.craft()==gen::Craft::Fighter;
    const auto axes=glm::mat3(plane.body(1.f));
    // A seat fires up from the cockpit. From a cabin door push outboard
    // above the wing, carrying the aircraft's full velocity in both cases.
    const auto feet=fighter ? plane.worldPoint(plane.spec().eye+glm::vec3(0,1.35f,0))
                            : door+glm::dvec3(axes[1]*2.05f+axes[0]*.45f);
    const auto kick=fighter ? axes[1]*12.f : axes[0]*6.f+axes[1]*3.5f;
    const auto velocity=plane.velocity()+kick;
    descent_.begin(velocity,plane.forward());
    player_->teleport(feet,velocity);
    player_->face(descent_.yaw);
    footFirstPerson_=aiming_=false;
    lastYaw_=player_->yaw();
    follow_={};
    follow_.range=5.8f;
    follow_.height=1.05f;
    follow_.snap(glm::vec3(feet-followOrigin_),descent_.yaw);
}

void Play::stepDescent(glm::vec2 arrows) {
    constexpr float dt=phys::World::kStep;
    const auto velocity=descent_.advance(player_->velocity(),arrows,dt,kWind);
    player_->face(descent_.yaw);
    player_->travel(velocity,dt);
    const auto at=player_->position();
    const auto surface=phys::swimSurface(plan_.island(),{at.x,at.z},waterTime_.value_or(float(time_)));
    const bool wet=surface && at.y<=*surface && !player_->onGround();
    if (!wet && !player_->onGround()) return;

    // Sample impact before the character sweep zeroes the vertical speed.
    // Carry just a short run-out into a successful landing.
    const float fall=std::max(0.f,-velocity.y);
    const float lateral=glm::length(glm::vec2(velocity.x,velocity.z));
    const float damage=std::max(0.f,lateral-23.f)*.035f+
                       (wet ? std::max(0.f,fall-14.f)*.05f : std::max(0.f,fall-8.5f)*.075f);
    descent_={};
    if (wet) {
        player_->teleport({at.x,*surface-phys::Player::kSwimDepth,at.z});
        phys::stepSwimmer(*player_,{},dt,surface,particles_);
    } else {
        player_->launch(glm::vec3(velocity.x,0,velocity.z)*std::min(1.f,5.f/std::max(.01f,lateral)));
    }
    hurtPlayer(damage);
    if (damage>.1f && health_>0.f && !wet) knockPlayer(player_->velocity());
}

void Play::drawDescent(std::vector<weapons::Draw>& out) const {
    if (!people_ || !player_) return;
    std::vector<glm::mat4> joints;
    const auto anchors=anim::airWaterSkin(people_->rig(0),descentPose(descent_,player_->velocity()),player_->yaw(),joints);
    drawParachute(out,descent_,anchors,player_->drawnPosition(world_.alpha()),firstPerson());
}
