                                                                                           
                                                                                             
                                                                              
                                                                                              
                                                                                           
                                                        
#pragma once

#include "gl.hpp"
#include "missions/director.hpp"

#include <glm/glm.hpp>

#include <vector>

class Markers {
public:
    gl::Program program;                                                

    void set(std::vector<missions::Marker> markers) { markers_ = std::move(markers); }
                                                                                      
    void draw(const glm::mat4& viewProj, glm::dvec3 renderOrigin, double seconds, GLuint emptyVao);

private:
    std::vector<missions::Marker> markers_;
    std::vector<glm::vec4> verts_;                                                    
    gl::Buffer buffer_;
    std::size_t capacity_ = 0;          
};
