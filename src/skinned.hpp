                                                                                            
                                                                                             
                                                                                        
                                                                                    
#pragma once

#include "anim/rig.hpp"
#include "gl.hpp"

#include <glm/glm.hpp>

#include <vector>

class Skinned {
public:
                                                                        
    void init(const std::vector<anim::SkinVertex>& vertices, int jointsPerInstance);
    bool ready() const { return count_ > 0; }
                                                                                            
                                                                              
    void set(std::vector<glm::dvec3> origins, std::vector<glm::mat4> joints, std::vector<glm::vec4> tints = {});
                                                                                            
    void prepare(glm::dvec3 renderOrigin);
                                                                                     
    long long draw(const gl::Program& program) const;

private:
    gl::Buffer mesh_, skin_, joints_, tints_;
    gl::VertexArray vao_;
    GLsizei count_ = 0;
    int perCharacter_ = 0;
    std::vector<glm::dvec3> origins_;
    std::vector<glm::mat4> local_, render_;
    std::vector<glm::vec4> tint_;
};
