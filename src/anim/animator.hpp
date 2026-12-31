                                                                                              
                                                  
                                                                                             
                                                                                               
                                                                                           
                          
                                                                                         
                                                                               
                                                                                              
                                                                                          
                                                                                             
                                                                                             
                                                                                        
                                                                             
                                                                                          
                                                   
                                                                                              
                                                                                            
                                                                             
                                                                                  
#pragma once

#include "anim/rig.hpp"

#include <cstdint>
#include <vector>

namespace anim {

enum class Loco : std::uint8_t { Idle, Move, Jump, Fall, Land, Down, GetUp, GetUpFront, Sit, GetIn, Reach };
enum class Act : std::uint8_t { None, Down, GetUp, GetUpFront, Sit, GetIn, Reach };
enum class Arms : std::uint8_t { Holstered, Equipped, Aiming };

struct Talk {
    float jaw = 0.0f;                                         
    float left = 0.0f, right = 0.0f;                                                     
};

struct MotionInput {
    float speed = 0.0f;                           
    float verticalSpeed = 0.0f;              
    float turnRate = 0.0f;                                           
    bool onGround = true;
    Arms arms = Arms::Holstered;
    Act act = Act::None;
    float phase = 0.0f;                                           
    float weaponKick = 0.0f, weaponSlash = 1.0f, punch = 0.0f, weaponPitch = 0.f;
    bool weaponHeavy = false, weaponKnife = false;
    float steer = 0.0f;                                                 
};

class Animator {
public:
    static constexpr float kWalkSpeed = 1.6f, kRunSpeed = 4.5f;                              
    static constexpr float kCoyote = 0.2f;                                    

    explicit Animator(const Rig& rig);
    void update(const MotionInput& in, float dt);
    void setTalk(const Talk& t);                         
                                                      
    void takeOver(const Pose& pose);
                                                                                              
    void skin(float yaw, std::vector<glm::mat4>& out) const;
    int joints() const { return int(rig_->joints.size()) + 1; }
                                                                       
    static std::vector<SkinVertex> itemMesh(int joint);

    Loco state() const { return state_; }
                                                                                            
    int footfalls() const { return footfalls_; }
    float runWeight() const { return run_; }
    float aimWeight() const { return aim_; }
    const Pose& pose() const { return pose_; }

private:
    void enter(Loco s, float fade);
    Pose evaluate() const;

    const Rig* rig_;
    int idleClip_, walkClip_, runClip_, jumpClip_, leapClip_, aimClip_, downClip_, upFrontClip_;
    int sitClip_, getInClip_, reachClip_;
    float actPhase_ = 0.0f, steer_ = 0.0f;
    int handNode_, hipNode_, jawNode_, chestNode_, headNode_;
    int armNodes_[4];                                                                   
    Talk talk_;
    std::vector<float> armMask_;
    Loco state_ = Loco::Idle;
    float time_ = 0.0f, phase_ = 0.0f, air_ = 0.0f, run_ = 0.0f;
    float lookTurn_=0.f, drive_=0.f, lastSpeed_=0.f;
    float leap_ = 0.0f;                                                                        
    float fade_ = 1.0f, fadeLen_ = 0.2f;
    Pose from_, pose_;
    Arms arms_ = Arms::Holstered;
    bool knife_ = false;
    float pitch_=0.f;
    float aim_ = 0.0f, lean_ = 0.0f, kick_ = 0.0f, slash_ = 1.0f, heavy_ = 0.0f, punch_ = 0.0f;
    int footfalls_ = 0;
};

}                   
