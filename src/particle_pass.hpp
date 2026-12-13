                                                                                             
                                                                                     
                                                                                            
                                                                                      
                                                                                           
                                                    
#pragma once

#include "fx/particles.hpp"
#include "gl.hpp"

#include <glm/glm.hpp>

#include <vector>

class ParticlePass {
public:
    gl::Program program;                                                

    void set(const std::vector<fx::Particle>& particles) { particles_ = particles; }
                                                                                      
    void draw(const glm::mat4& view, const glm::mat4& viewProj, glm::dvec3 renderOrigin, glm::vec3 eye, float near,
              float far, GLuint sceneDepth, GLuint emptyVao);

private:
    std::vector<fx::Particle> particles_;
    std::vector<glm::vec4> data_;                                                            
    gl::Buffer buffer_;
    std::size_t capacity_ = 0;          
};
