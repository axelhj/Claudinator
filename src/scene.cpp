#include "scene.hpp"

namespace {

Vertex vert(glm::vec3 p, glm::vec3 n, glm::vec2 uv, const Surface& s) {
    return {p, n, uv, s.tint, static_cast<std::uint32_t>(s.material), 0};
}

}  // namespace

void addQuad(std::vector<Vertex>& out, glm::vec3 c, glm::vec3 u, glm::vec3 v, const Surface& s) {
    const glm::vec3 n = glm::normalize(glm::cross(u, v));
    const glm::vec3 p[4] = {c - u - v, c + u - v, c + u + v, c - u + v};
    const float lu = 2.0f * glm::length(u), lv = 2.0f * glm::length(v);
    const glm::vec2 uv[4] = {{0, 0}, {lu, 0}, {lu, lv}, {0, lv}};
    for (int i : {0, 1, 2, 0, 2, 3}) out.push_back(vert(p[i], n, uv[i], s));
}

void addBox(std::vector<Vertex>& out, glm::vec3 c, glm::vec3 h, const Surface& s, bool bottom) {
    const glm::vec3 x{h.x, 0, 0}, y{0, h.y, 0}, z{0, 0, h.z};
    addQuad(out, c + x, -z, y, s);  // +X
    addQuad(out, c - x, z, y, s);   // -X
    addQuad(out, c + y, z, x, s);   // +Y
    if (bottom) addQuad(out, c - y, x, z, s);  // -Y
    addQuad(out, c + z, x, y, s);   // +Z
    addQuad(out, c - z, -x, y, s);  // -Z
}
