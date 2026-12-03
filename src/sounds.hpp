// The game's sounds (pure: no SDL): once a frame, from the game's state, it steers the mixer.
// - The listener is the camera; a new game stops every voice.
// - A mission giver's babble plays in the head while they talk.
// - Gunshots at the player; the driven car's engine (its revs and throttle) and tyre squeal
//   (by how fast it slides sideways); engines on the two nearest traffic cars (revs from their
//   speed through made-up gears); a thump wherever a car's velocity jumps (a crash); a soft
//   footstep at each heel strike or landing of the player's animator while on the ground; a
//   knock where a fence panel is hit; a boom where a car blows up.
// - The ambience (wind, surf, birds, a hum of traffic) by where the camera is.
#pragma once

#include "audio/mixer.hpp"
#include "camera.hpp"
#include "rng.hpp"
#include "traffic/obstacle.hpp"

#include <array>
#include <cstdint>
#include <vector>

struct Game;
class Play;

class Sounds {
public:
    void update(Game& game, bool playing, const Camera& camera, float dt, audio::Mixer& m);

private:
    void car(const Play& play, audio::Mixer& m);
    void pilotEngine(const Play& play, audio::Mixer& m);
    void traffic(const std::vector<traffic::Obstacle>& cars, glm::vec3 near, audio::Mixer& m);
    void crashes(const std::vector<traffic::Obstacle>& cars, float dt, audio::Mixer& m);
    void steps(const Play& play, audio::Mixer& m);
    void trains(const Play& play, glm::vec3 near, audio::Mixer& m);
    void ambience(const Game& game, glm::vec3 at, audio::Mixer& m);
    void quiet(audio::Mixer& m);  // the continuous voices off
    std::uint64_t seed() { return rng::hash(0x50D5, n_++); }

    const Game* game_ = nullptr;
    int talker_ = -1, babble_ = 0;
    int shots_ = 0;
    std::size_t blasts_ = 0;  // explosions heard
    int engine_ = 0, squeal_ = 0;  // the driven car's
    int pilotEngine_ = 0;
    int train_ = 0;                // the nearest train's
    std::array<int, 4> ambience_{};  // wind, surf, birds, hum
    struct Slot {
        int voice = 0;
        glm::vec2 at{1e9f};
    };
    std::array<Slot, 2> traffic_{};
    std::vector<traffic::Obstacle> last_;  // the cars last frame
    float sinceThump_ = 1.0f;
    int footfalls_ = -1;  // the animator's count last frame; -1: not on foot
    std::uint64_t n_ = 0;
};
