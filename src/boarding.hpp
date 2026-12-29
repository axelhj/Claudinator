                                                                                            
                               
                                                                                           
                                                                                         
                                                                                              
                                                                                            
                                                             
                                                                                             
                      
                                                                                              
                                                                                                
                    
#pragma once

#include "anim/animator.hpp"
#include "gen/plants.hpp"

#include <glm/glm.hpp>

#include <optional>
#include <vector>

namespace boarding {

enum class Stage { Walk, Open, PullOut, In, Shut, Seated, OpenOut, Out, ShutOut, Done };

struct Person {
    glm::vec3 at{0.0f};
    float yaw = 0.0f;
    anim::Act act = anim::Act::None;
    float phase = 0.0f, speed = 0.0f;
};

inline constexpr float kWalk = 1.9f, kRun = 5.f;
inline constexpr float kOpen = 0.45f, kStep = 0.8f, kShut = 0.35f, kPull = 0.8f;      

class Sequence {
public:
                                                                                             
    static Sequence in(gen::Model m, glm::vec3 from, bool jack);
    static Sequence out(gen::Model m);
                                                                    
    static Sequence seated(gen::Model m);

    void update(float dt, bool sprint = false);
    Stage stage() const { return stage_; }
    bool seated() const { return stage_ == Stage::Seated; }
    bool done() const { return stage_ == Stage::Done; }
    float door() const;                                        
    Person player() const;
                                                               
    std::optional<Person> driver() const;
                                                                                                
    std::optional<Person> takeDriverOut();
                                                                          
    glm::vec3 standing() const { return stand_; }
                                                                                  
    glm::vec3 pulledTo() const { return pulled_; }

private:
    explicit Sequence(gen::Model m);
    void next();
    float span() const;                              

    Stage stage_ = Stage::Seated;
    float t_ = 0.0f, speed_ = kWalk;
    glm::vec3 onPath(float metres) const;
    bool bike_ = false, jack_ = false, handed_ = false, pending_ = false;
    std::vector<glm::vec3> path_;                               
    float pathLength_ = 0.0f;
    glm::vec3 stand_{0.0f}, seat_{0.0f}, pulled_{0.0f};
};

}                       
