                                                                                              
                                                              
                                                                
                                                                                            
                                                                                               
                                                                                            
                                                                                            
                                                                   
                                                                               
#pragma once

#include "audio/distant_blast.hpp"
#include "audio/jet_mix.hpp"
#include "camera.hpp"
#include "rng.hpp"
#include "replay_motion.hpp"
#include "traffic/obstacle.hpp"

#include <array>
#include <cstdint>
#include <vector>

struct Game;
class Play;

class Sounds {
public:
    void update(Game& game, bool playing, const Camera& camera, float dt, bool night, float rain, bool active, audio::Mixer& m);

    const replay::Motion& motion() const { return motion_; }
    float stepWeight() const { return stepWeight_; }

private:
    replay::Motion motion_;
    audio::PatrolMix patrol_;
    float stepWeight_=-1.f;
    void car(const Play& play, audio::Mixer& m);
    void pilotEngine(const Play& play, audio::Mixer& m);
    void nearbyJet(const Game& game, audio::Mixer& m);
    void traffic(const Play& play, const std::vector<traffic::Obstacle>& cars, glm::vec3 near, audio::Mixer& m);
    void crashes(const std::vector<traffic::Obstacle>& cars, float dt, audio::Mixer& m);
    void steps(const Play& play, audio::Mixer& m);
    void trains(const Play& play, glm::vec3 near, audio::Mixer& m);
    void ambience(const Game& game, glm::vec3 at, bool night, float rain, audio::Mixer& m);
    void quiet(audio::Mixer& m);                              
    std::uint64_t seed() { return rng::hash(0x50D5, n_++); }

    const Game* game_ = nullptr;
    int talker_ = -1, babble_ = 0;
    int shots_ = 0;
    audio::BlastArrivals arrivals_;
    int engine_ = 0, squeal_ = 0;                     
    int pilotEngine_ = 0, heliInlet_ = 0, warning_ = 0;
    float nextAlert_=0.f;
    void flightInstruments(const Play& play,const terrain::Island& land,float dt,audio::Mixer& m);
    audio::JetMix pilotJet_, outsideJet_;
    int train_ = 0;                                      
    std::array<int, 5> ambience_{};
    struct Slot {
        int voice = 0;
        glm::vec2 at{1e9f};
    };
    std::array<Slot, 2> traffic_{};
    std::vector<traffic::Obstacle> last_;                        
    float sinceThump_ = 1.0f;
    int footfalls_ = -1;                                                     
    std::uint64_t n_ = 0;
};
