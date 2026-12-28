                                                                                               
                                                                                              
                                                                                               
                                                                                               
                                                                                               
#pragma once

#include "audio/source.hpp"

#include <glm/glm.hpp>

#include <memory>
#include <vector>

namespace audio {

struct Listener {
    glm::dvec3 pos{0.0};
    glm::vec3 right{1.0f, 0.0f, 0.0f};                     
};

                                                         
class Mixer {
public:
    static constexpr float kNear = 4.0f;

                                                          
    int play(std::unique_ptr<Source> s, float gain = 1.0f);
    // One centered intercom feed with priority over the world mix.
    int playHeadset(std::unique_ptr<Source> s);
                           
    int play(std::unique_ptr<Source> s, glm::dvec3 pos, float gain = 1.0f, float reach = 150.0f, float radius = kNear);
    void move(int id, glm::dvec3 pos);
    void setGain(int id, float gain);
    void stop(int id);
    void stopAll() { voices_.clear(); headset_ = 0; duck_ = 0.f; }
    bool playing(int id) const { return find(id) != nullptr; }
    Source* source(int id) const;                                                                 
    std::size_t voices() const { return voices_.size(); }
    void setListener(const Listener& l) { listener_ = l; }
    const Listener& listener() const { return listener_; }

                                                                                             
    void render(float* stereo, int frames);

private:
    struct Voice {
        int id = 0;
        std::unique_ptr<Source> src;
        bool positioned = false;
        glm::dvec3 pos{0.0};
        float gain = 1.0f, reach = 150.0f, radius = kNear;
        float l = 0.0f, r = 0.0f;                                              
        bool fresh = true;                                              
    };
    Voice* find(int id) const;
    void targets(const Voice& v, float& l, float& r) const;

    std::vector<Voice> voices_;
    int next_ = 1;
    int headset_ = 0;
    float duck_ = 0.f;
    Listener listener_;
    std::vector<float> scratch_;
};

float distanceGain(float d, float reach, float radius = Mixer::kNear);

}                    
