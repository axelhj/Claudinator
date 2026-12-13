                                                                                            
                                                                                      
                                                                                              
                                                            
                                                                                       
                                                            
                                                  
#pragma once

#include "gl.hpp"
#include "instancing.hpp"

#include <string>

class Impostors {
public:
    static constexpr int kSize = 256;                    
    static constexpr int kLevels = 9;

                                                                                             
                              
    bool bake(const std::string& shaderDir, const Instancing& plants, GLuint materialAlbedo);
    GLuint albedo() const { return albedo_.get(); }
    GLuint normal() const { return normal_.get(); }

private:
    gl::Texture albedo_, normal_, depth_;
    gl::Framebuffer fbo_;
};
