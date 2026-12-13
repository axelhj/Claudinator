                                                                                           
                                                                                            
                                                                                              
                                                                                           
#pragma once

#include "gl.hpp"
#include "vehicle_draw.hpp"

#include <span>

#include <glm/glm.hpp>

class Ocean {
public:
    gl::Program program;                                                

                                                                                        
    void copyDepth(GLuint sceneFbo, glm::ivec2 size);
    GLuint depth() const { return depth_.get(); }                                      
                                                                                                 
                                                                         
    void draw(const glm::mat4& viewProj, glm::vec3 cameraPos, glm::dvec2 renderOrigin,
              float seconds, float cloudSeconds, GLuint envMap, GLuint emptyVao, std::span<const BoatWake> wake) const;

private:
    gl::Texture depth_;
    gl::Framebuffer fbo_;
    glm::ivec2 size_{0, 0};
};
