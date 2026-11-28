#include "sounds.hpp"

#include "audio/babble.hpp"
#include "game.hpp"

void Sounds::update(Game& game, bool playing, const Camera& camera, float, audio::Mixer& m) {
    if (&game != game_) {
        m.stopAll();
        *this = Sounds();
        game_ = &game;
    }
    m.setListener({camera.pos, camera.right()});

    std::uint64_t seed = 0;
    float pitch = 0.0f;
    const int who = playing && game.givers.voice(seed, pitch) ? game.givers.talking() : -1;
    if (who != talker_) {
        m.stop(babble_);
        babble_ = who >= 0 ? m.play(std::make_unique<audio::Babble>(seed, pitch), 1.0f) : 0;
        talker_ = who;
    }
}
