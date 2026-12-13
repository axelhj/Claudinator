                                                                                           
                                                                                             
                                                                                             
                                                                                
#pragma once

#include "material_id.hpp"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <string>
#include <string_view>
#include <vector>

namespace anim {

struct Trs {
    glm::vec3 t{0.0f};
    glm::quat r{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 s{1.0f};
};
using Pose = std::vector<Trs>;                 

struct Node {
    std::string name;
    int parent = -1;
    Trs rest;
};

struct Joint {
    int node = 0;
    glm::mat4 inverseBind{1.0f};
};

struct Channel {
    enum Path { Translation, Rotation, Scale };
    int node = 0;
    Path path = Rotation;
    bool step = false;
    std::vector<float> times;
    std::vector<glm::vec4> values;                            
};

struct Clip {
    std::string name;
    float duration = 0.0f;
    std::vector<Channel> channels;
};

struct SkinVertex {
    glm::vec3 pos{0.0f}, normal{0.0f, 1.0f, 0.0f};
    glm::vec2 uv{0.0f};                                      
    glm::vec3 color{1.0f};                                        
    glm::u8vec4 joints{0};                             
    glm::vec4 weights{1.0f, 0.0f, 0.0f, 0.0f};
    Material material = Material::TrimPaint;
    std::uint32_t windowId = 0;                                      
};

struct Rig {
    std::vector<Node> nodes;
    std::vector<Joint> joints;
    std::vector<Clip> clips;
    std::vector<SkinVertex> vertices;              
    int clip(std::string_view name) const;                  
    int node(std::string_view name) const;
};

Pose restPose(const Rig& rig);
                                                                                                
void sample(const Clip& clip, float t, bool loop, Pose& pose);
                                                                                          
void blend(Pose& a, const Pose& b, float w);
void blend(Pose& a, const Pose& b, float w, const std::vector<float>& mask);
                                                     
std::vector<float> subtreeMask(const Rig& rig, int root);
                                  
std::vector<glm::mat4> globals(const Rig& rig, const Pose& pose);
                                                                                  
void skinMatrices(const Rig& rig, const std::vector<glm::mat4>& global, const glm::mat4& model,
                  std::vector<glm::mat4>& out);

}                   
