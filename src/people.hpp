                                                                                            
                                                                                                                                        
                                                                                               
                                   
#pragma once

#include "anim/human_mesh.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

class People {
public:
    static constexpr int kVariants = 24;
    static constexpr int kGivers = 5;                       
    static constexpr int giver(int series) { return kVariants + series; }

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
