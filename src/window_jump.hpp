#pragma once

#include "gen/interior.hpp"
#include "player.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

// A short assisted run-up. The player still goes through CharacterVirtual
// for every step, so an obstruction can stop either the approach or the jump.
struct WindowJump {
    glm::dvec3 target;
    glm::vec2 outward;
    std::size_t paneIndex;
    float remaining=.6f;
    bool airborne=false;

    static std::optional<WindowJump> nearby(const gen::InteriorPlan& p,const phys::Player& player,
                                           const phys::World& world) {
        if (p.broken.empty() || !player.onGround()) return {};
        const auto feet=player.position();
        const auto at=p.local(feet);
        const int level=p.floorAt(at.y);
        const auto& f=p.floors[std::size_t(level)];
        if (std::abs(at.y-(level ? f.base : p.door.y))>.2f) return {};
        const auto walls=footprintWalls(f.bounds.min,f.bounds.max,f.base);
        float nearest=1.55f;
        std::optional<WindowJump> result;
        for (std::size_t i=0;i<p.broken.size();++i) {
            const auto& pane=p.broken[i];
            if (pane.floor!=level) continue;
            const auto& frame=walls[std::size_t(pane.face)].frame;
            const auto delta=at-frame.origin;
            const float distance=-glm::dot(delta,frame.out);
            if (distance<.1f || distance>=nearest) continue;
            const auto& gap=pane.opening;
            const float x=glm::dot(delta,frame.right);
            constexpr float margin=phys::Player::kRadius+.12f;
            if (gap.w()<2*margin || x<gap.min.x-.23f || x>gap.max.x+.23f) continue;
            const float aim=std::clamp(x,gap.min.x+margin,gap.max.x-margin);
            const auto normal=frame.out.z*p.front+frame.out.x*glm::vec2(p.front.y,-p.front.x);
            const auto start=feet+glm::dvec3(0,1.2,0);
            // Check for obstructions on the room side of the opening.
            const auto target=p.world(frame.at(aim,delta.y+1.2f,-.45f));
            const glm::vec3 ray(target-start);
            const float length=glm::length(ray);
            if (length>.08f && world.sphereCast(start,ray/length,length,.06f)<length) continue;
            nearest=distance;
            result=WindowJump{p.world(frame.at(aim,gap.centre().y,-.1f)),normal,i};
        }
        return result;
    }

    // The target stays on the same pane even at corners. Wait until the
    // shoulders are clear of the jamb before launching across the sill.
    bool step(phys::Player& player, const gen::InteriorPlan& p) {
        remaining-=phys::World::kStep;
        if (remaining<=0.f) return false;
        const glm::vec2 right(outward.y,-outward.x);
        const auto delta=target-player.position();
        const glm::vec2 horizontal(delta.x,delta.z);
        const float side=glm::dot(horizontal,right);
        if (!airborne) {
            if (!player.onGround()) return false;
            if (std::abs(side)>.065f) {
                player.step({.move=right*std::clamp(side*2.7f,-.5f,.5f)},phys::World::kStep);
                return true;
            }
            if (paneIndex>=p.broken.size()) return false;
            const auto& pane=p.broken[paneIndex];
            const auto& floor=p.floors[std::size_t(pane.floor)];
            const float y=p.local(player.position()).y-floor.base;
            const float sill=pane.opening.min.y-y;
            const float headroom=pane.opening.max.y-y-phys::Player::kHeight;
            const float rise=std::min(std::max(.68f,sill+.28f),headroom-.05f);
            if (rise<std::max(.32f,sill+.065f)) return false;
            player.face(std::atan2(outward.x,-outward.y));
            player.launch({outward.x*4.f,std::sqrt(19.62f*rise),outward.y*4.f});
            airborne=true;
            remaining=.52f;
        }
        if (glm::dot(horizontal,outward)<-.58f) return false;
        player.step({.move=outward},phys::World::kStep);
        return true;
    }
};
