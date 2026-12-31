                                                                                            
                                                                                                                                        
                                                                                               
                                   
#pragma once

#include "anim/field_kit.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

class People {
public:
    static constexpr int kVariants = 24;
    static constexpr int kGivers = 5;                       
    static constexpr int giver(int series) { return kVariants + series; }

    static constexpr int kPilot=kVariants+kGivers+military::kit::kLooks;
    static constexpr int kJacket=kPilot+1, kLeather=kPilot+2, kRiding=kPilot+3;
    static constexpr int kRiders=8;
    static constexpr int kOfficer=kRiding+kRiders, kMotorOfficer=kOfficer+2, kScram=kOfficer+3;
    static constexpr int rider(int id) { return kRiding+int(unsigned(id)%kRiders); }

    explicit People(std::uint64_t seed);
    const std::vector<anim::Rig>& rigs() const { return rigs_; }
    const anim::Rig& rig(int variant) const { return rigs_[std::size_t(variant)]; }
    const anim::Look& look(int variant) const { return looks_[std::size_t(variant)]; }
    static constexpr int kCloseDetail = 3;                                                          
    const std::vector<std::vector<anim::SkinVertex>>& close() const { return close_; }
                                                                                               
    int joints() const { return int(rigs_.front().joints.size()) + 1; }

private:
    std::vector<anim::Look> looks_;
    std::vector<anim::Rig> rigs_;
    std::vector<std::vector<anim::SkinVertex>> close_;
};

                                                                                                     
                                                                          
void lineup(const People& people, glm::dvec3 centre, float yaw, float time, std::vector<int>& variants,
            std::vector<glm::dvec3>& feet, std::vector<glm::mat4>& joints, bool playerOnly = false);
