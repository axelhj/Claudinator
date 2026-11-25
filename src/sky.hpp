// Sky lighting baked from the analytic sky in shaders/common.glsl: a mipmapped environment
// cubemap for reflections (rougher surfaces read blurrier mips) and SH irradiance for diffuse
// ambient. The sun never moves, so this bakes once at start and again on F5.
#pragma once

#include "gl.hpp"
#include "sh.hpp"

#include <string>

class Sky {
public:
    static constexpr int kEnvSize = 128;   // texels per face side at mip 0
    static constexpr int kEnvLevels = 8;   // 128 .. 1
    static constexpr int kShLevel = 2;     // mip read back for SH (32 x 32 per face)

    // Renders bake_sky.frag into the cubemap and projects it to SH. On a shader error keeps the
    // previous bake and returns false.
    bool bake(const std::string& shaderDir);
    bool ready() const { return bool(envMap_); }
    GLuint envMap() const { return envMap_.get(); }
    const sh::Coeffs& irradiance() const { return irradiance_; }  // E / pi, see sh.hpp

private:
    gl::Texture envMap_;
    gl::Framebuffer fbo_;
    sh::Coeffs irradiance_{};
};
