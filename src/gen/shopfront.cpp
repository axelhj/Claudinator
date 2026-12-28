#include "gen/shopfront.hpp"

#include "rng.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace gen {

namespace {

constexpr std::array<glm::vec3, 6> kBoards{{{0.08f, 0.2f, 0.14f}, {0.35f, 0.06f, 0.07f}, {0.06f, 0.08f, 0.2f},
                                            {0.05f, 0.05f, 0.05f}, {0.45f, 0.3f, 0.12f}, {0.2f, 0.25f, 0.28f}}};
constexpr std::array<glm::vec3, 6> kCanvas{{{0.55f, 0.08f, 0.07f}, {0.08f, 0.3f, 0.16f}, {0.1f, 0.16f, 0.4f},
                                            {0.75f, 0.55f, 0.12f}, {0.3f, 0.3f, 0.32f}, {0.45f, 0.12f, 0.3f}}};
constexpr float kFascia = 0.8f, kSignHeight = 0.6f, kReach = 1.3f, kDrop = 0.55f, kValance = 0.25f;

                                                    
void sheet(MeshBuilder& m, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d) {
    const glm::vec2 t0(0.0f), t1(glm::length(b - a), 0.0f), t2(glm::length(b - a), glm::length(c - b)), t3(0.0f, glm::length(c - b));
    m.quad(a, b, c, d, t0, t1, t2, t3);
    m.quad(a, d, c, b, t0, t3, t2, t1);
}

// Cut one scallop per stripe. A fan anchored at the top corner keeps the
// fabric grain vertical and adds just three triangles on each side.
void scallop(MeshBuilder& m, const Frame& frame, float x0, float x1, float y) {
    const auto top = frame.at(x0, y, kReach);
    const glm::vec2 uv{x0, kValance};
    glm::vec2 ta{x0, .081f};
    auto a = frame.at(x0, y - kValance + ta.y, kReach);
    const glm::vec2 hem[]{{glm::mix(x0, x1, .2f), .017f}, {(x0 + x1) * .5f, 0.f},
                          {glm::mix(x0, x1, .8f), .017f}, {x1, .081f}, {x1, kValance}};
    for (const auto tb : hem) {
        const auto b = frame.at(tb.x, y - kValance + tb.y, kReach);
        m.tri(top, a, b, uv, ta, tb);
        m.tri(top, b, a, uv, tb, ta);
        a = b;
        ta = tb;
    }
}

}              

Shop nextShop(Rng& random, int total, int remaining, bool spanish) {
    const int bays = std::min(remaining, total <= 3 ? total : random.chance(.5f) ? 2 : 3);
    return {bays, random.pick(kBoards), random.pick(kCanvas),
            random.below(kShopNames) + (spanish ? kShopNames : 0)};
}

void shopfront(MeshBuilder& m, const Wall& w, const FacadeSpec& f, std::uint64_t seed, int lod) {
    if (lod >= 2 || w.width < 4.0f) return;
    const float usable = w.width - 2.0f * f.corner;
    const Repeat bays = repeatAlong(usable, f.bay);
    const float top = f.groundHeight - 0.15f, fasciaLo = top - kFascia;
    auto r = shopRng(seed);
    int bay = 0;
    while (bay < bays.count) {
        const auto [n, board, canvas, name] = nextShop(r, bays.count, bays.count - bay, f.frenchBalconies);
        const float x0 = f.corner + float(bay) * bays.step, x1 = x0 + float(n) * bays.step;
                                   
        m.surface = {Material::TrimPaint, board * 0.8f};
        m.block(w.frame, {{x0 + 0.05f, fasciaLo}, {x1 - 0.05f, top}}, 0.0f, 0.12f);
        const float sw = std::min((x1 - x0) * 0.8f, 6.0f), sx = (x0 + x1 - sw) * 0.5f, sy = fasciaLo + (kFascia - kSignHeight) * 0.5f;
        const glm::vec3 q[4] = {w.frame.at(sx, sy, 0.125f), w.frame.at(sx + sw, sy, 0.125f), w.frame.at(sx + sw, sy + kSignHeight, 0.125f),
                                w.frame.at(sx, sy + kSignHeight, 0.125f)};
        // The shader receives width in decimetres. Use exactly the same
        // width for the texture so even narrow borders meet both edges.
        const auto dm = std::uint32_t(std::lround(sw * 10.0f));
        const float tw = float(dm) * .1f;
        const glm::vec2 t[4] = {{0.0f, 0.0f}, {tw, 0.0f}, {tw, kSignHeight}, {0.0f, kSignHeight}};
        const std::uint32_t id = 4u | dm << 4 | name << 12;
        for (const int i : {0, 1, 2, 0, 2, 3})
            m.vertices().push_back({q[i], w.frame.out, t[i], board, std::uint32_t(Material::Sign), id});
                                                                                                   
        const float y = fasciaLo - 0.05f;
        for (int k = 0; k < n; ++k) {
            const float a0 = x0 + float(k) * bays.step + 0.15f, a1 = a0 + bays.step - 0.3f;
            const int stripes = lod == 0 ? std::max(1, int((a1 - a0) / 0.3f)) : 1;
            for (int s = 0; s < stripes; ++s) {
                const float b0 = glm::mix(a0, a1, float(s) / float(stripes)), b1 = glm::mix(a0, a1, float(s + 1) / float(stripes));
                m.surface = {Material::Cloth, s % 2 && lod == 0 ? glm::vec3(0.9f, 0.88f, 0.82f) : canvas};
                const glm::vec3 p0 = w.frame.at(b0, y, 0.0f), p1 = w.frame.at(b1, y, 0.0f);
                const glm::vec3 p2 = w.frame.at(b1, y - kDrop, kReach), p3 = w.frame.at(b0, y - kDrop, kReach);
                sheet(m, p3, p2, p1, p0);
                if (!lod) scallop(m, w.frame, b0, b1, y - kDrop);
                else sheet(m, w.frame.at(b0, y - kDrop - kValance, kReach),
                           w.frame.at(b1, y - kDrop - kValance, kReach), p2, p3);
            }
        }
        bay += n;
    }
}

}                  
