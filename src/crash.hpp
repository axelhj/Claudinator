                                                                               
                                                                                          
                                                                                              
                                                           
#pragma once

#include "physics.hpp"

#include <cstdint>
#include <unordered_map>
#include <vector>

namespace phys {

class CrashKicks {
public:
    static constexpr float kCooldown = 0.6f;      

                                                                              
    void apply(World& world, float dt);
    int kicks() const { return kicks_; }
    const std::vector<Crash>& crashes() const { return last_; }                            

private:
    void kick(World& world, JPH::BodyID id, glm::vec3 normal, float speed);
    std::vector<Crash> last_;
    std::unordered_map<std::uint32_t, float> kicked_;                                     
    float clock_ = 0.0f;
    int kicks_ = 0;
};

}                   
