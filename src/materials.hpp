// Material textures baked on the GPU from shaders/bake_material.frag: two mipmapped 2D arrays
// with one layer per Material (material_id.hpp). Bakes once at start and again on F5.
//   albedo: sRGB rgb = albedo, a = roughness
//   detail: rg = tangent-space normal xy (0.5 + 0.5 n), b = ambient occlusion, a = metallic
#pragma once

#include "gl.hpp"
#include "material_id.hpp"

#include <string>

class Materials {
public:
    static constexpr int kSize = 512;  // texels per side: 4 mm per texel over a 2 m tile
    static constexpr int kLevels = 10;

    // On a shader error keeps the previous bake and returns false.
    bool bake(const std::string& shaderDir);
    bool ready() const { return bool(albedo_); }
    GLuint albedo() const { return albedo_.get(); }
    GLuint detail() const { return detail_.get(); }

private:
    gl::Texture albedo_, detail_;
    gl::Framebuffer fbo_;
};
