// Material textures baked on the GPU from shaders/bake_material.frag: two mipmapped 2D arrays
// with one layer per Material (material_id.hpp). Bakes once at start and again on F5.
//   albedo: sRGB rgb = albedo, a = roughness
//   detail: rg = tangent-space normal xy (0.5 + 0.5 n), b = ambient occlusion, a = metallic
// and the foliage patterns (shaders/bake_leaves.frag, read by foliage.glsl): a mipmapped RG8
// array, r = leaf brightness x coverage / 1.5, g = coverage. Layers: the leaf and needle shell
// tiles, then kLeafVariants cards each of broadleaf, needles, small leaves and blossoms.
#pragma once

#include "gl.hpp"
#include "material_id.hpp"

#include <string>

class Materials {
public:
    static constexpr int kSize = 512;  // texels per side: 4 mm per texel over a 2 m tile
    static constexpr int kLevels = 10;
    static constexpr int kLeafVariants = 4, kLeafLayers = 2 + 4 * kLeafVariants;
    static constexpr int kLeafSize = 1024, kLeafLevels = 11;  // sharp leaves within a metre or two

    // On a shader error keeps the previous bake and returns false.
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
