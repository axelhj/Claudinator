#include "sh.hpp"

#include <doctest.h>

#include <functional>

namespace {

// Texels of a cubemap whose radiance is f(direction), as Sky::bake reads them back.
std::vector<glm::vec4> cube(int size, const std::function<float(glm::vec3)>& f) {
    std::vector<glm::vec4> t;
    for (int face = 0; face < 6; ++face)
        for (int j = 0; j < size; ++j)
            for (int i = 0; i < size; ++i) {
                const float u = (float(i) + 0.5f) / float(size) * 2.0f - 1.0f;
                const float v = (float(j) + 0.5f) / float(size) * 2.0f - 1.0f;
                t.emplace_back(f(sh::cubeDir(face, u, v)), 0.0f, 0.0f, 1.0f);
            }
    return t;
}

}  // namespace

TEST_CASE("cubeDir inverts the GL cube-map face selection") {
    // GL spec table: major axis -> face, sc, tc; s = (sc / |ma| + 1) / 2, t likewise.
    for (int face = 0; face < 6; ++face) {
        for (glm::vec2 uv : {glm::vec2(0.0f), glm::vec2(0.5f, -0.25f), glm::vec2(-0.9f, 0.8f)}) {
            const glm::vec3 d = sh::cubeDir(face, uv.x, uv.y);
            const glm::vec3 a = glm::abs(d);
            int f = 0;
            float sc = 0, tc = 0, ma = 0;
            if (a.x >= a.y && a.x >= a.z) {
                f = d.x > 0 ? 0 : 1, sc = d.x > 0 ? -d.z : d.z, tc = -d.y, ma = a.x;
            } else if (a.y >= a.z) {
                f = d.y > 0 ? 2 : 3, sc = d.x, tc = d.y > 0 ? d.z : -d.z, ma = a.y;
            } else {
                f = d.z > 0 ? 4 : 5, sc = d.z > 0 ? d.x : -d.x, tc = -d.y, ma = a.z;
            }
            CHECK(f == face);
            CHECK(sc / ma == doctest::Approx(uv.x));
            CHECK(tc / ma == doctest::Approx(uv.y));
        }
    }
}

TEST_CASE("constant radiance gives the same irradiance everywhere") {
    const sh::Coeffs c = sh::toIrradiance(sh::project(cube(16, [](glm::vec3) { return 2.0f; }), 16));
    for (glm::vec3 n : {glm::vec3(0, 1, 0), glm::vec3(0, -1, 0), glm::normalize(glm::vec3(1, 2, -3))})
        CHECK(sh::evaluate(c, n).x == doctest::Approx(2.0f).epsilon(1e-3));
}

TEST_CASE("sky dome irradiance: lit from above, dark from below") {
    // Radiance 1 above the horizon, 0 below: E / pi = (1 + n.y) / 2 exactly in bands 0-1,
    // and the band-2 term of a hemisphere is zero, so SH9 reproduces it.
    const auto dome = [](glm::vec3 d) { return d.y > 0.0f ? 1.0f : 0.0f; };
    const sh::Coeffs c = sh::toIrradiance(sh::project(cube(32, dome), 32));
    CHECK(sh::evaluate(c, {0, 1, 0}).x == doctest::Approx(1.0f).epsilon(0.01));
    CHECK(sh::evaluate(c, {1, 0, 0}).x == doctest::Approx(0.5f).epsilon(0.01));
    CHECK(std::abs(sh::evaluate(c, {0, -1, 0}).x) < 0.01f);
}
