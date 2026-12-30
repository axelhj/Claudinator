#pragma once

#include "game.hpp"
#include "region_cache.hpp"
#include "world_atlas.hpp"
#include "province_survey.hpp"

// Keep play live as the survey window follows a drive, flight or train.
// Only the ocean seam requires rebasing chart-local coordinates.
struct OceanTravel {
    std::optional<town::Passage> trip;
    glm::dvec3 shift{0.};
    Camera view;

    void check(const Game& game,const Camera& camera,bool playing,RegionCache& regions) {
        const auto& frame=game.world.plan().frame();
        if (!frame.planetary || (playing && !game.play.spawned())) return;
        const auto at=playing ? game.play.travelPosition() : camera.precisePosition();
        const glm::dvec2 p(at.x,at.z);
        const double half=town::kChartSpan*.5;
        const double extent=std::max(std::abs(p.x),std::abs(p.y));
        const auto next=town::locate(frame,p);
        if (next.region==frame.id && !town::province::leaving(frame,p)) {
            if (extent>half-85000.) {
                const auto across=town::locate(frame,p*((half+1.)/extent));
                auto target=town::planet(frame.worldSeed)[across.region];
                if (frame.streaming) target=town::province::around(target,across.local);
                regions.prefetch(target,nullptr,true);
            } else if (frame.streaming) {
                const auto d=p-town::province::centre(frame.province);
                const auto reach=std::max(std::abs(d.x),std::abs(d.y));
                if (reach>town::province::span*.5-20000.) {
                    const auto ahead=p+d*std::max(0.,(town::province::span*.5+30.)/reach-1.);
                    regions.prefetch(town::province::around(frame,ahead));
                }
            }
            return;
        }
        trip=next;
        shift={next.local.x-p.x,0.,next.local.y-p.y};
        view=camera;
    }

    void arrive(Camera& camera) const {
        const auto* ground=camera.ground;
        camera=view;
        camera.ground=ground;
        camera.place(view.precisePosition()+shift);
    }
};
