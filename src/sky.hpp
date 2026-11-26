// Sky lighting baked from the analytic sky in shaders/common.glsl: a mipmapped environment
// cubemap for reflections (rougher surfaces read blurrier mips) and SH irradiance for diffuse
// ambient. The sun never moves, so SH bakes once at start and again on F5; the cubemap also
// shows the drifting clouds, so the renderer refreshes it every ~0.5 s (no SH readback). Also
// bakes the tiling cloud coverage map (bake_clouds.frag, see clouds.glsl).
#pragma once

#include "gl.hpp"
#include "sh.hpp"

#include <glm/glm.hpp>

#include <string>

class Sky {
public:
    static constexpr int kEnvSize = 128;   // texels per face side at mip 0
    static constexpr int kEnvLevels = 8;   // 128 .. 1
    static constexpr int kShLevel = 2;     // mip read back for SH (32 x 32 per face)
    static constexpr int kCloudSize = 512;  // coverage texels per side (~23 m each)

    // Compiles bake_sky.frag, renders the cubemap (clouds seen from the world origin) and
    // projects it to SH. On a shader error keeps the previous bake and returns false.
    bool bake(const std::string& shaderDir);
    // Re-renders the cubemap with the clouds seen from `eye` (world) at `cloudSeconds`.
    void refresh(glm::vec3 eye, float cloudSeconds);
    bool ready() const { return envMap_ && cloudMap_; }
    GLuint envMap() const { return envMap_.get(); }
    GLuint cloudMap() const { return cloudMap_.get(); }
    const sh::Coeffs& irradiance() const { return irradiance_; }  // E / pi, see sh.hpp

private:
    bool bakeClouds(const std::string& shaderDir);

    gl::Program program_;
    gl::Texture envMap_, cloudMap_;
    gl::Framebuffer fbo_;
    gl::VertexArray emptyVao_;
    sh::Coeffs irradiance_{};
};
