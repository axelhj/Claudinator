// The mission givers (pure): a person in the series' look (People::giver) standing at each
// offered start (Director::offered) within kRange of the player, on the sidewalk, idle, facing the road. Only while
// no run is active. Unseen (draws() leaves them out; the start's beacon marks the spot) till
// their talk, the cutscene, begins. Stopping by one (on foot within kTalkReach, or a car within kCarReach)
// starts a talk: the giver speaks to the camera like a TV reporter (shot(): half-body, to one
// side), jaw flapping, forearms up in stiff gestures. Moving off ends it; the game accepts
// with E (talking(), then stopTalk()). The jaw follows the giver's babble (voice()), so the
// sound the app plays from the same seed and pitch is in step. In a taxi the next fare waits
// at its start too, as a passer-by (not talking).
#pragma once

#include "anim/animator.hpp"
#include "audio/babble.hpp"
#include "missions/director.hpp"
#include "people.hpp"

#include <glm/glm.hpp>

#include <optional>
#include <vector>

namespace missions {

class Givers {
public:
    static constexpr double kRange = 150.0;  // m from the player a giver stands
    static constexpr double kTalkReach = 3.0, kCarReach = 8.0, kLeave = 12.0;  // m
    static constexpr float kStop = 0.6f;  // s stood (slower than 1 m/s) before a talk starts

    explicit Givers(const People& people) : people_(people) {}

    // player: where the player (or their car) is, and its ground speed.
    void update(const Director& d, const town::Plan& plan, glm::dvec2 player, float speed, bool driving, float dt,
                bool taxi = false);
    int talking() const { return talking_; }  // the mission talked about; -1 if none
    void stopTalk() { talking_ = -1, babble_.reset(); }
    // The camera for the talk: eye and the point it looks at (world); false if none.
    bool shot(glm::dvec3& eye, glm::dvec3& target) const;
    float jaw() const { return jaw_; }  // how open the talker's jaw is (0..1)
    // The talker's voice (audio::Babble's seed and pitch); false if nobody talks.
    bool voice(std::uint64_t& seed, float& pitch) const;
    // The mission of the giver nearest `p` within `reach`; -1 if none.
    int near(glm::dvec2 p, double reach) const;
    // Where giver `id` stands (feet) and faces; false if not standing.
    bool where(int id, glm::dvec3& feet, float& yaw) const;
    // Appends the givers to draw (Renderer::setCharacters): the talker and taxi fares only.
    void draws(std::vector<int>& variants, std::vector<glm::dvec3>& feet, std::vector<glm::mat4>& joints) const;
    std::size_t count() const { return givers_.size(); }

private:
    struct Giver {
        int id;
        int variant;
        glm::dvec3 feet;
        float yaw;
        float pitch;  // Hz of the voice
        anim::Animator animator;
        bool fare;    // a taxi fare: seen, waiting by the road
    };
    const People& people_;
    std::vector<Giver> givers_;
    int talking_ = -1;
    std::optional<audio::Babble> babble_;  // the talker's syllables, for the jaw
    float stopped_ = 0.0f, time_ = 0.0f, jaw_ = 0.0f;
};

}  // namespace missions
