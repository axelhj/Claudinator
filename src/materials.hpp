                                                                                              
                                                                                      
                                             
                                                                                            
                                                                                             
                                                                                               
                                                                                         
#pragma once

#include "gl.hpp"
#include "material_id.hpp"

#include <string>

class Materials {
public:
    static constexpr int kSize = 512;                                                    
    static constexpr int kLevels = 10;
    static constexpr int kLeafVariants = 4, kLeafLayers = 2 + 6 * kLeafVariants;
    static constexpr int kLeafSize = 1024, kLeafLevels = 11;                                       

                                                                   
    bool bake(const std::string& shaderDir);
    bool ready() const { return bool(albedo_); }
    GLuint albedo() const { return albedo_.get(); }
    GLuint detail() const { return detail_.get(); }
    GLuint leaves() const { return leaves_.get(); }

private:
    bool bakeLeaves(const std::string& shaderDir);
    gl::Texture albedo_, detail_, leaves_;
    gl::Framebuffer fbo_;
};
