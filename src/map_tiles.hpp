#pragma once

#include "gl.hpp"
#include "map_image.hpp"

#include <imgui.h>
#include <chrono>
#include <cmath>
#include <future>
#include <map>

class MapTiles {
public:
    struct Layer {
        std::future<std::vector<std::uint8_t>> pending;
        gl::Texture tex;
    };
    static void upload(Layer& l, int size) {
        if (l.tex || !l.pending.valid() || l.pending.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        const std::vector<std::uint8_t> rgba = l.pending.get();
        GLuint id = 0;
        glCreateTextures(GL_TEXTURE_2D, 1, &id);
        l.tex = gl::Texture(id);
        glTextureStorage2D(id, 1 + int(std::log2(double(size))), GL_RGBA8, size, size);
        glTextureSubImage2D(id, 0, 0, 0, size, size, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
        glGenerateTextureMipmap(id);
        glTextureParameteri(id, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTextureParameteri(id, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTextureParameteri(id, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTextureParameteri(id, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }

    // Each tile covers 512 of the 16384 logical pixels, plus two border texels
    // for filtering and the terrain normal on either side of the visible edge.
    template<class Screen>
    void draw(const town::Plan& plan, ImDrawList* dl, Screen screen, glm::dvec2 centre,
              glm::dvec2 viewHalf, glm::dvec2 origin, double half, double metresPerPixel) {
        constexpr int tiles = 32, pixels = 512, border = 2, size = pixels + 2 * border;
        const double step = 2.0 * half / tiles, texel = step / pixels;
        ready = true;
        if (metresPerPixel > 4.0 * texel) return;
        const glm::dvec2 start = origin - half;
        const glm::ivec2 lo = glm::max(glm::ivec2(0), glm::ivec2(glm::floor((centre - viewHalf - start) / step)));
        const glm::ivec2 hi = glm::min(glm::ivec2(tiles-1), glm::ivec2(glm::floor((centre + viewHalf - start) / step)));
        if ((hi.x-lo.x+1) * (hi.y-lo.y+1) > 96) return;
        if (job.pending.valid()) {
            upload(job, size);
            if (job.tex) cache.insert_or_assign(jobKey, std::move(job.tex));
        }
        // Keep only visible tiles. The independent job may finish after a pan.
        std::erase_if(cache, [&](const auto& entry) {
            const int x = entry.first % tiles, y = entry.first / tiles;
            return x < lo.x || y < lo.y || x > hi.x || y > hi.y;
        });
        double best = 1e30;
        int next = -1;
        glm::dvec2 nextCentre{};
        for (int y = lo.y; y <= hi.y; ++y) for (int x = lo.x; x <= hi.x; ++x) {
            const int key = y * tiles + x;
            const glm::dvec2 corner = start + step * glm::dvec2(x, y);
            const auto it = cache.find(key);
            if (it == cache.end()) {
                ready = false;
                const auto mid = corner + step * .5;
                const double distance = glm::distance(mid, centre);
                if (distance < best) { best = distance; next = key; nextCentre = mid; }
                continue;
            }
            constexpr float uv = float(border) / size;
            dl->AddImage(ImTextureID(std::uintptr_t(it->second.get())), screen(corner), screen(corner + step),
                         {uv, uv}, {1-uv, 1-uv});
        }
        if (next >= 0 && !job.pending.valid()) {
            jobKey = next;
            job.pending = std::async(std::launch::async, [&plan, nextCentre, texel] {
                return town::mapImage(plan, size, size * texel * .5, nextCentre);
            });
        }
    }

    bool ready = true;
private:
    Layer job;
    int jobKey = -1;
    std::map<int, gl::Texture> cache;
};
