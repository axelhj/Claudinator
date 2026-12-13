                                                                                   
                                                                                 
#pragma once

#include "cell_meshes.hpp"
#include "gl.hpp"
#include "grid.hpp"

#include <glm/glm.hpp>

#include <array>
#include <cmath>
#include <cstdint>

class FarMask {
public:
    static constexpr int kSize = 160;                                                                            
    static constexpr GLuint kUnit = 12;

                                                                                            
                                                     
    glm::ivec2 update(const CellMeshes& cells, glm::dvec2 camera, glm::dvec2 renderOrigin, double now) {
        if (!texture_) {
            GLuint id = 0;
            glCreateTextures(GL_TEXTURE_2D, 1, &id);
            glTextureStorage2D(id, 1, GL_R16UI, kSize, kSize);
            glTextureParameteri(id, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTextureParameteri(id, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            texture_ = gl::Texture(id);
        }
        const grid::CellCoord c = grid::cellAt(camera.x, camera.y);
        const glm::ivec2 lo(c.x - kSize / 2, c.z - kSize / 2);
        bits_.fill(0);
        const auto mark = [&](const GpuMesh& m, bool retiring = false) {
            const glm::ivec2 at = glm::ivec2(int(std::floor(m.origin.x / grid::kCellSize)),
                                             int(std::floor(m.origin.z / grid::kCellSize))) - lo;
            if (at.x >= 0 && at.y >= 0 && at.x < kSize && at.y < kSize) bits_[std::size_t(at.y * kSize + at.x)] = (m.groundIndices != 0 ? 0x100u : 0u) | (retiring ? 0u : m.farMask(now));
        };
        for (const auto& [key, m] : cells.leaving()) mark(m);
        for (const auto& [key, retired] : cells.retiring()) mark(retired, true);
        for (const auto& [key, m] : cells.cells()) mark(m);
        glTextureSubImage2D(texture_.get(), 0, 0, 0, kSize, kSize, GL_RED_INTEGER, GL_UNSIGNED_SHORT, bits_.data());
        glBindTextureUnit(kUnit, texture_.get());
        return lo - glm::ivec2(glm::round(renderOrigin / grid::kCellSize));
    }

private:
    gl::Texture texture_;
    std::array<std::uint16_t, kSize * kSize> bits_{};
};
