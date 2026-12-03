// A small mixer (pure, no SDL): voices (Sources) in the listener's head or at world positions,
// rendered to interleaved stereo. A positioned voice is at full gain within kNear, then falls
// as kNear / distance, fading out to nothing at its reach; it is panned by where it lies along
// the listener's right (equal power). Gains glide over each block, so a moving voice or a gain
// change never clicks. The mix passes a soft limiter. Single-threaded: the app locks round it.
#pragma once

#include "audio/source.hpp"

#include <glm/glm.hpp>

#include <memory>
#include <vector>

namespace audio {

struct Listener {
    glm::dvec3 pos{0.0};
    glm::vec3 right{1.0f, 0.0f, 0.0f};  // unit, horizontal
};

// Gain at distance d of a voice reaching `reach` metres.
float distanceGain(float d, float reach);

class Mixer {
public:
    static constexpr float kNear = 4.0f;

    // In the head (no position): both channels at `gain`.
    int play(std::unique_ptr<Source> s, float gain = 1.0f);
    // At a world position.
    int play(std::unique_ptr<Source> s, glm::dvec3 pos, float gain = 1.0f, float reach = 150.0f);
    void move(int id, glm::dvec3 pos);
    void setGain(int id, float gain);
    void stop(int id);
    void stopAll() { voices_.clear(); }
    bool playing(int id) const { return find(id) != nullptr; }
    Source* source(int id) const;  // to steer a continuous voice (an engine's revs); null if gone
    std::size_t voices() const { return voices_.size(); }
    void setListener(const Listener& l) { listener_ = l; }
    const Listener& listener() const { return listener_; }

    // The next `frames` stereo frames (left, right, ...); finished voices are dropped after.
    void render(float* stereo, int frames);

private:
    struct Voice {
        int id = 0;
        std::unique_ptr<Source> src;
        bool positioned = false;
        glm::dvec3 pos{0.0};
        float gain = 1.0f, reach = 150.0f;
        float l = 0.0f, r = 0.0f;  // the channel gains the last block ended on
        bool fresh = true;         // no last block: start at the target
    };
    Voice* find(int id) const;
    void targets(const Voice& v, float& l, float& r) const;

    std::vector<Voice> voices_;
    int next_ = 1;
    Listener listener_;
    std::vector<float> scratch_;
};

}  // namespace audio
