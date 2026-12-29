#include "gen/aircraft.hpp"
#include "mesh_checks.hpp"

#include <doctest.h>

#include <algorithm>
#include <limits>

namespace {

// Return the first opaque, front-facing triangle visible to the pilot.
// The outside of a fuselage cannot seal a cockpit when back faces are culled.
float opaqueDistance(const std::vector<Vertex>& body,glm::vec3 eye,glm::vec3 ray) {
    ray=glm::normalize(ray);
    float nearest=std::numeric_limits<float>::infinity();
    mesh_checks::forEachTriangle(body,[&](const Vertex& a,const Vertex& b,const Vertex& c) {
        if (a.material==std::uint32_t(Material::CarGlass) || a.material==std::uint32_t(Material::Glass)) return;
        const auto ab=b.pos-a.pos, ac=c.pos-a.pos, p=glm::cross(ray,ac);
        const float det=glm::dot(ab,p);
        if (det<=1.e-8f) return;
        const auto toEye=eye-a.pos, q=glm::cross(toEye,ab);
        const float u=glm::dot(toEye,p)/det, v=glm::dot(ray,q)/det;
        if (u<-.00001f || v<-.00001f || u+v>1.00001f) return;
        const float t=glm::dot(ac,q)/det;
        if (t>0.f) nearest=std::min(nearest,t);
    });
    return nearest;
}

} // namespace

TEST_CASE("every flight deck has an opaque back and a clear forward view") {
    for (int i=0;i<int(gen::Craft::Count);++i) {
        CAPTURE(i);
        const auto craft=gen::Craft(i);
        const auto body=gen::craftBody(craft,true);
        const auto eye=gen::craftSpec(craft).eye;
        mesh_checks::checkValid(body,.30f);
        const bool wide=craft==gen::Craft::Widebody;
        CHECK(opaqueDistance(body,eye,{0,0,1})>5.f);
        for (float x : {-.30f,0.f,.30f}) {
            for (float y : {-.25f,0.f,.18f}) {
                CAPTURE(x);
                CAPTURE(y);
                const float rear=opaqueDistance(body,eye,{x,y,-1});
                CHECK(rear>.18f);
                CHECK(rear<(wide ? 4.1f : 1.95f));
            }
        }
        // The fighter retains the overhead view through its bubble canopy.
        const float up=opaqueDistance(body,eye,{0,1,0});
        if (craft==gen::Craft::Fighter) CHECK(up>2.f);
        else {
            CHECK(up>.10f);
            CHECK(up<(wide ? 1.1f : .45f));
        }
    }
}

TEST_CASE("widebody leaves space behind the pilot and a continuous headliner overhead") {
    constexpr auto craft=gen::Craft::Widebody;
    const auto body=gen::craftBody(craft,true);
    const auto eye=gen::craftSpec(craft).eye;
    CHECK(opaqueDistance(body,eye,{0,0,-1})>3.f);
    for (int x=-3;x<=3;++x) {
        for (int y=-1;y<=3;++y) {
            CAPTURE(x);
            CAPTURE(y);
            const float distance=opaqueDistance(body,eye,{.36f*x,.5f*y,-1.f});
            CHECK(distance<4.65f);
        }
    }
    for (int x=-2;x<=2;++x) {
        for (int z=-2;z<=1;++z) {
            CAPTURE(x);
            CAPTURE(z);
            const float distance=opaqueDistance(body,eye,{.42f*x,1.f,.50f*z});
            CHECK(distance>.45f);
            CHECK(distance<1.8f);
        }
    }
}
