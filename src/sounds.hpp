// The game's sounds (pure: no SDL): once a frame, from the game's state, it steers the mixer.
// The listener is the camera; a mission giver's babble plays while they talk.
#pragma once

#include "audio/mixer.hpp"
#include "camera.hpp"

struct Game;

class Sounds {
public:
    void update(Game& game, bool playing, const Camera& camera, float dt, audio::Mixer& m);

private:
    const Game* game_ = nullptr;  // a new game stops every voice
    int talker_ = -1, babble_ = 0;
};
