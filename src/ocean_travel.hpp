#pragma once

#include "game.hpp"
#include "region_cache.hpp"
#include "world_atlas.hpp"

// The open sea is the only place that can change simulation frames.
// Precompute the next layout while approaching the edge. Keep the
// existing session live until the arriving session is ready.
struct OceanTravel {
    std::optional<town::atlas::Trip> trip;
    glm::dvec3 shift{0.};
    Camera view;

    void check(const Game& game,const Camera& camera,bool playing,RegionCache& regions) {
        const auto& frame=game.world.plan().frame();
        if (!frame.planetary || (playing && !game.play.spawned())) return;
        const auto at=playing ? game.play.travelPosition() : camera.precisePosition();
        const glm::dvec2 p(at.x,at.z);
        const double half=town::kChartSpan*.5;
        const double extent=std::max(std::abs(p.x),std::abs(p.y));
        if (extent<half-85000.) return;
        const auto next=town::locate(frame,p);
        if (next.region==frame.id) {
            const auto across=town::locate(frame,p*((half+1.)/extent));
            regions.prefetch(town::planet(frame.worldSeed)[across.region],nullptr,true);
            return;
        }
        trip=town::atlas::Trip{next.region,next.local};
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
