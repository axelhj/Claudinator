#include "cull.hpp"
#include "shadow.hpp"

#include <doctest.h>

#include <glm/gtc/matrix_transform.hpp>

namespace {

cull::Aabb box(glm::vec3 c, float h) { return {c - glm::vec3(h), c + glm::vec3(h)}; }

// Camera at the origin looking down -Z, 90 degree fov, square, near 1, far 100.
const glm::mat4 kViewProj =
    glm::perspective(glm::radians(90.0f), 1.0f, 1.0f, 100.0f) *
    glm::lookAt(glm::vec3(0.0f), glm::vec3(0, 0, -1), glm::vec3(0, 1, 0));

}  // namespace

TEST_CASE("bounds of vertices") {
    std::vector<Vertex> v;
    addBox(v, {1, 2, 3}, {0.5f, 1.0f, 2.0f}, {Material::Concrete});
    const cull::Aabb b = cull::bounds(v);
    CHECK(b.min == glm::vec3(0.5f, 1.0f, 1.0f));
    CHECK(b.max == glm::vec3(1.5f, 3.0f, 5.0f));
    CHECK(cull::bounds(std::vector<Vertex>{}).empty());
    CHECK(!b.empty());
}

TEST_CASE("perspective frustum keeps boxes in front and drops the rest") {
    const cull::Frustum f = cull::frustum(kViewProj);
    CHECK(cull::visible(f, box({0, 0, -10}, 1)));       // straight ahead
    CHECK(cull::visible(f, box({0, 0, -100.5f}, 1)));   // straddles the far plane
    CHECK(cull::visible(f, box({10.5f, 0, -10}, 1)));   // straddles the right side
    CHECK(!cull::visible(f, box({0, 0, 10}, 1)));       // behind
    CHECK(!cull::visible(f, box({0, 0, -200}, 1)));     // past the far plane
    CHECK(!cull::visible(f, box({30, 0, -10}, 1)));     // off to the right
    CHECK(!cull::visible(f, box({0, -30, -10}, 1)));    // below
    // A flat box (cell ground) under the camera, reaching forward into view.
    CHECK(cull::visible(f, {{-50, -2, -50}, {50, -2, 50}}));
}

TEST_CASE("shadow cascade frustum keeps casters toward the sun") {
    const glm::vec3 pos{0, 2, 0}, fwd{0, 0, -1};
    const shadow::Cascade c = shadow::fitCascade(pos, fwd, 1.0f, 1.5f, 0.1f, 30.0f);
    const cull::Frustum f = cull::frustum(c.viewProj);
    CHECK(cull::visible(f, box({0, 0, -15}, 1)));  // in the slice
    // A tall caster outside the camera view but toward the sun still shadows the slice.
    CHECK(cull::visible(f, box(glm::vec3(0, 0, -15) + shadow::kSunDir * 300.0f, 1)));
    CHECK(!cull::visible(f, box({0, 0, -400}, 1)));  // far down the view, no shadow here
    CHECK(!cull::visible(f, box(glm::vec3(0, 0, -15) - shadow::kSunDir * 300.0f, 1)));
}
