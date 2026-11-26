// Tree impostors (GL): each tree model's LOD 0 mesh baked from the side and from above into
// two texture-array layers (gen::ImpostorFrame says what they cover), which its LOD 1
// billboard shows (shaders/impostor.glsl). Baked with pbr.vert + bake_impostor.frag, at start
// and on F5 (the leaf patterns and materials go into them).
//   albedo: sRGB rgb = albedo x coverage (premultiplied, so mips don't bleed the empty
//           background into the crown's edge), a = coverage
//   normal: rgb = view-space normal (0.5 + 0.5 n)
#pragma once

#include "gl.hpp"
#include "instancing.hpp"

#include <string>

class Impostors {
public:
    static constexpr int kSize = 256;  // texels per side
    static constexpr int kLevels = 9;

    // Binds the material albedo array to unit 3 itself. On a shader error keeps the previous
    // bake and returns false.
    bool bake(const std::string& shaderDir, const Instancing& plants, GLuint materialAlbedo);
    GLuint albedo() const { return albedo_.get(); }
    GLuint normal() const { return normal_.get(); }

private:
    gl::Texture albedo_, normal_, depth_;
    gl::Framebuffer fbo_;
};
