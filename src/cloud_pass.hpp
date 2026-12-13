                                                                                              
                                                                                       
                                                                                 
                                                                                            
                                                                                            
                                                                                   
#pragma once

#include "gl.hpp"

#include <glm/glm.hpp>

class CloudPass {
public:
    gl::Program march, blur, up;                                                

                                                                                           
                                              
    void draw(GLuint targetFbo, glm::ivec2 size, const glm::mat4& invViewProj, glm::vec3 cameraPos,
              glm::vec2 renderOrigin, float cloudTime, GLuint sceneDepth, GLuint cloudMap, GLuint emptyVao);

private:
    gl::Texture color_, limit_, blurred_;
    gl::Framebuffer fbo_, blurFbo_;
    glm::ivec2 size_{0, 0};
};
