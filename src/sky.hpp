                                                                                           
                                                                                              
                                                                                            
                                                                                              
                                                                           
#pragma once

#include "gl.hpp"
#include "sh.hpp"

#include <glm/glm.hpp>

#include <string>

class Sky {
public:
    static constexpr int kEnvSize = 128;                                   
    static constexpr int kEnvLevels = 8;              
    static constexpr int kShLevel = 2;                                               
    static constexpr int kCloudSize = 512;                                          

                                                                                          
                                                                                      
    bool bake(const std::string& shaderDir);
                                                                                        
    void refresh(glm::vec3 eye, float cloudSeconds);
    bool ready() const { return envMap_ && cloudMap_; }
    GLuint envMap() const { return envMap_.get(); }
    GLuint cloudMap() const { return cloudMap_.get(); }
    const sh::Coeffs& irradiance() const { return irradiance_; }                       

private:
    bool bakeClouds(const std::string& shaderDir);

    gl::Program program_;
    gl::Texture envMap_, cloudMap_;
    gl::Framebuffer fbo_;
    gl::VertexArray emptyVao_;
    sh::Coeffs irradiance_{};
};
