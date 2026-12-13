                                                                                            
                                                                                             
                                                                                                  
                                                                         
                                                                                        
#pragma once

#include "anim/human.hpp"
#include "anim/skin_builder.hpp"

#include <cstdint>
#include <vector>

namespace anim {

enum class Hair : std::uint8_t { Bald, Buzz, Short, Bob, Long, Ponytail, Bun };
enum class Hat : std::uint8_t { None, Cap, Beanie };
enum class Top : std::uint8_t { Tee, Polo, Flannel, TrackJacket, Blazer, Blouse, Dress };
enum class Bottom : std::uint8_t { Jeans, Chinos, TrackPants, Shorts, Skirt };
enum class Shoes : std::uint8_t { Sneakers, Boots, Smart };

struct Look {
    Build build;
    glm::vec3 skin{0.6f, 0.4f, 0.3f}, hairColor{0.05f}, eyes{0.03f, 0.02f, 0.01f};
    Hair hair = Hair::Short;
    Hat hat = Hat::None;
    glm::vec3 hatColor{0.1f};
    bool beard = false;
    Top top = Top::Tee;
    glm::vec3 topColor{0.5f}, accent{1.0f};                                                     
    Bottom bottom = Bottom::Jeans;
    glm::vec3 bottomColor{0.1f, 0.15f, 0.3f};
    Shoes shoes = Shoes::Sneakers;
    glm::vec3 shoeColor{0.8f};
};

                                                                             
Look randomLook(std::uint64_t seed, Sex sex);
                                                                                          
                 
std::vector<SkinVertex> humanMesh(const Look& look, int detail = 1);
                                                 
void humanHead(SkinBuilder& b, const Look& look);

}                   
