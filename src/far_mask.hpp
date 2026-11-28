// Which cells round the camera draw a mesh (GL): an R8UI texture of kSize² cells, 1 where a
// cell mesh is drawn (shown or fading out), so the far ground (pbr.frag, uFarMask) is cut away
// exactly where the cells cover it, not by distance: a cell not in yet, or one past the range
// kept till its far tile is in, leaves no hole and no overlap.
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
    static constexpr int kSize = 160;  // cells a side: ±20 km, where cells past the range may linger (world.hpp)
    static constexpr GLuint kUnit = 12;

    // Refills the mask round `camera` (world xz) and binds it; `renderOrigin`: whole cells.
    // Returns the render-space cell of texel (0, 0).
    glm::ivec2 update(const CellMeshes& cells, glm::dvec2 camera, glm::dvec2 renderOrigin) {
        if (!texture_) {
            GLuint id = 0;
            glCreateTextures(GL_TEXTURE_2D, 1, &id);
            glTextureStorage2D(id, 1, GL_R8UI, kSize, kSize);
            texture_ = gl::Texture(id);
        }
        const grid::CellCoord c = grid::cellAt(camera.x, camera.y);
        const glm::ivec2 lo(c.x - kSize / 2, c.z - kSize / 2);
        bits_.fill(0);
        const auto mark = [&](const GpuMesh& m) {
            const glm::ivec2 at = glm::ivec2(int(std::floor(m.origin.x / grid::kCellSize)),
                                             int(std::floor(m.origin.z / grid::kCellSize))) - lo;
            if (at.x >= 0 && at.y >= 0 && at.x < kSize && at.y < kSize) bits_[std::size_t(at.y * kSize + at.x)] = 1;
        };
        for (const auto& [key, m] : cells.cells()) mark(m);
        for (const auto& [key, m] : cells.leaving()) mark(m);
        glTextureSubImage2D(texture_.get(), 0, 0, 0, kSize, kSize, GL_RED_INTEGER, GL_UNSIGNED_BYTE, bits_.data());
        glBindTextureUnit(kUnit, texture_.get());
        return lo - glm::ivec2(glm::round(renderOrigin / grid::kCellSize));
    }

private:
    gl::Texture texture_;
    std::array<std::uint8_t, kSize * kSize> bits_{};
};
