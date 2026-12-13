                                                                                           
                                                                                                                    
                                                                                             
                                                                                                           
                                                                                              
                                                                                           
                                                                                            
                                                                                             
                                                  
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
    static constexpr double kRange = 150.0;                                     
    static constexpr double kTalkReach = 3.0, kCarReach = 8.0, kLeave = 12.0;      
    static constexpr float kStop = 0.6f;                                                     

    explicit Givers(const People& people) : people_(people) {}

                                                                        
    void update(const Director& d, const town::Plan& plan, glm::dvec2 player, float speed, bool driving, float dt,
                bool taxi = false);
    int talking() const { return talking_; }                                         
    void stopTalk() { talking_ = -1, babble_.reset(); }
                                                                                     
    bool shot(glm::dvec3& eye, glm::dvec3& target) const;
    float jaw() const { return jaw_; }                                        
                                                                                  
    bool voice(std::uint64_t& seed, float& pitch) const;
                                                                       
    int near(glm::dvec2 p, double reach) const;
                                                                       
    bool where(int id, glm::dvec3& feet, float& yaw) const;
                                                                                            
    void draws(std::vector<int>& variants, std::vector<glm::dvec3>& feet, std::vector<glm::mat4>& joints) const;
    std::size_t count() const { return givers_.size(); }

private:
    struct Giver {
        int id;
        int variant;
        glm::dvec3 feet;
        float yaw;
        float pitch;                    
        anim::Animator animator;
        bool fare;                                             
    };
    const People& people_;
    std::vector<Giver> givers_;
    int talking_ = -1;
    std::optional<audio::Babble> babble_;                                        
    float stopped_ = 0.0f, time_ = 0.0f, jaw_ = 0.0f;
};

}                       
