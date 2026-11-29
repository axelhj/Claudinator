// Builds skinned triangle lists for procedural bodies (pure; used by human_mesh / human_head):
// tubes of elliptic rings (limbs, torso, shoes), parametric surfaces (head, hair, ears) and
// boxes (buttons, soles, brims). Every triangle gets one Paint (crisp colour borders) and is
// wound to face along its vertices' normals. uvs are metres, for the material textures.
// With `detail` > 1 (people up close) a tube gets detail - 1 rings between its stations on a
// smooth curve (Catmull-Rom, binds blended) and detail times the sides, shaped by its ShapeAt,
// normals from the refined surface; callers refine their surfaces themselves.
#pragma once

#include "anim/rig.hpp"

#include <glm/glm.hpp>

#include <functional>
#include <vector>

namespace anim {

struct Paint {
    glm::vec3 color{1.0f};
    Material material = Material::TrimPaint;
};

struct Bind {
    glm::u8vec4 joints{0};
    glm::vec4 weights{1.0f, 0.0f, 0.0f, 0.0f};
};
inline Bind bind(int j) { return {glm::u8vec4(std::uint8_t(j), 0, 0, 0), {1.0f, 0.0f, 0.0f, 0.0f}}; }
// a -> b as t goes 0 -> 1.
inline Bind bind(int a, int b, float t) {
    return {glm::u8vec4(std::uint8_t(a), std::uint8_t(b), 0, 0), {1.0f - t, t, 0.0f, 0.0f}};
}
// Between two binds (their joints merged, the four heaviest kept).
Bind mix(const Bind& a, const Bind& b, float t);

class SkinBuilder {
public:
    struct Station {
        glm::vec3 c;   // ring centre
        float a, b;    // radii along the tube's two ring axes
        Bind bind;
    };
    // Paint of the triangle round point p at angle theta (0 = +A, pi/2 = +B).
    using PaintAt = std::function<Paint(glm::vec3 p, float theta)>;
    // A radius scale (1: none) round the ring centred at c, at angle theta, s stations along
    // (0 .. count - 1, fractional between them).
    using ShapeAt = std::function<float(glm::vec3 c, float theta, float s)>;
    int detail = 1;

    explicit SkinBuilder(std::vector<SkinVertex>& out) : out_(out) {}

    void tri(const SkinVertex& a, const SkinVertex& b, const SkinVertex& c);
    // Rings through the stations in the A-B plane; `square` > 2 squares the ellipses off.
    void tube(const std::vector<Station>& st, glm::vec3 A, glm::vec3 B, int around, const PaintAt& paint,
              bool capStart, bool capEnd, float square = 2.0f, const ShapeAt& shape = {});
    // A surface pos(u, v), u and v in [0, 1], nu x nv quads; normals by differences, turned
    // away from `inside`. bindAt(p) binds each vertex. twoSided adds the back faces.
    void surface(const std::function<glm::vec3(float, float)>& pos, int nu, int nv, glm::vec3 inside,
                 const Paint& paint, const std::function<Bind(glm::vec3)>& bindAt, bool twoSided = false);
    void ellipsoid(glm::vec3 c, glm::vec3 r, int around, int rings, const Paint& paint, const Bind& b);
    // A box of half extents h, turned by rot, centred at c.
    void box(glm::vec3 c, glm::vec3 h, const glm::mat3& rot, const Paint& paint, const Bind& b);

private:
    std::vector<SkinVertex>& out_;
};

}  // namespace anim
