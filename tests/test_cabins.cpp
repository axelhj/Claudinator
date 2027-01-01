#include "gen/aircraft.hpp"
#include "mesh_checks.hpp"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <limits>

namespace {

// Return the first front-facing triangle of the requested type.
// The outside of a fuselage cannot seal a cockpit when back faces are culled.
float surfaceDistance(const std::vector<Vertex>& body,glm::vec3 eye,glm::vec3 ray,bool glass) {
    ray=glm::normalize(ray);
    float nearest=std::numeric_limits<float>::infinity();
    mesh_checks::forEachTriangle(body,[&](const Vertex& a,const Vertex& b,const Vertex& c) {
        const bool pane=a.material==std::uint32_t(Material::CarGlass) || a.material==std::uint32_t(Material::Glass);
        if (glass!=pane) return;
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

float opaqueDistance(const std::vector<Vertex>& body,glm::vec3 eye,glm::vec3 ray) {
    return surfaceDistance(body,eye,ray,false);
}

}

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
        const float up=opaqueDistance(body,eye,{0,1,0});
        if (craft==gen::Craft::Fighter) CHECK(up>2.f);
        else {
            CHECK(up>.10f);
            CHECK(up<(wide ? 1.1f : .45f));
        }
    }
}

TEST_CASE("jet side liners reach the aft bulkhead below the edge of the canopy") {
    for (auto craft:{gen::Craft::Jet,gen::Craft::Widebody}) {
        const auto eye=gen::craftSpec(craft).eye;
        const auto cabin=gen::craftBody(craft,true);
        const bool wide=craft==gen::Craft::Widebody;
        if (wide) {
            CHECK(opaqueDistance(cabin,eye,{1.6f,-.1f,-1})<4.5f);
            CHECK(opaqueDistance(cabin,eye,{1.6f,-.3f,-1})<4.5f);
        } else CHECK(opaqueDistance(cabin,eye,{1.2f,-.5f,-1})<1.8f);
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

TEST_CASE("jet noses taper straight to a low tip without a chin below the windshield") {
    for (auto craft:{gen::Craft::Jet,gen::Craft::Widebody}) {
        const bool wide=craft==gen::Craft::Widebody;
        CAPTURE(wide);
        const auto body=gen::craftBody(craft,false);
        const float base=wide ? 28.f : 5.14f, length=wide ? 4.60f : 2.46f;
        const auto edges=[&](float t) {
            const float z=base+length*t;
            // The centre post follows the painted surface, clear of the inset glass.
            const float top=12.f-opaqueDistance(body,{0,12,z},{0,-1,0});
            const float bottom=opaqueDistance(body,{0,0,z},{0,1,0});
            const float half=5.f-opaqueDistance(body,{5,.5f*(top+bottom),z},{-1,0,0});
            return glm::vec3(top,bottom,half);
        };
        // The dashboard and cabin floor must stay inside the narrower shell.
        for (bool detailed:{false,true}) {
            const auto shell=gen::craftBody(craft,detailed);
            const float y=wide ? 6.095f : 2.035f;
            const float z=wide ? 29.055f : 6.01f;
            for (float side:{-1.f,1.f}) {
                const glm::vec3 from{side*5,y,z}, ray{-side,0,0};
                const auto p=from+ray*opaqueDistance(shell,from,ray);
                const auto section=edges((z-base)/length);
                const float cy=.5f*(section.x+section.y);
                CHECK(glm::length(glm::vec2(p.x/section.z,(p.y-cy)/(section.x-cy)))<1.001f);
            }
        }
        const auto a=edges(.05f), b=edges(.95f);
        CHECK(b.y>a.y);
        CHECK(a.x-b.x>b.y-a.y);
        CHECK(b.z<a.z*.15f);
        for (float t:{.2f,.4f,.55f,.7f,.85f}) {
            CAPTURE(t);
            const auto view=edges(t);
            CHECK(glm::length(view-glm::mix(a,b,(t-.05f)/.9f))<.002f);
        }
    }
}

TEST_CASE("widebody cockpit has three short, separated panes per side in both camera models") {
    for (bool detailed:{false,true}) {
        CAPTURE(detailed);
        const auto body=gen::craftBody(gen::Craft::Widebody,detailed);
        const auto probe=[&](glm::vec3 from,glm::vec3 ray,bool glass) {
            CAPTURE(from.x);
            CAPTURE(from.y);
            CAPTURE(from.z);
            const float distance=surfaceDistance(body,from,ray,glass);
            CHECK(distance<5.f);
            CHECK(distance<surfaceDistance(body,from,ray,!glass));
        };
        probe({0,7.04f,33},{0,0,-1},false);
        if (detailed) {
            const auto eye=gen::craftSpec(gen::Craft::Widebody).eye;
            // Keep the approach visible through the smaller windshield.
            for (float x:{-.14f,0.f,.14f})
                CHECK(opaqueDistance(body,eye,{x,-.12f,1})>5.f);
        }
        for (float side:{-1.f,1.f}) {
            for (float y:{6.44f,7.04f,7.62f})
                probe({side*.65f,y,33},{0,0,-1},y==7.04f);
            for (float z:{27.34f,28.f,28.28f})
                probe({side*5,7.04f,z},{-side,0,0},z!=28.f);
        }
        for (const auto& v:body) {
            if (v.pos.z<26.4f || v.material!=std::uint32_t(Material::CarGlass)) continue;
            CHECK(v.pos.y>6.59f);
            CHECK(v.pos.y<7.5f);
            CHECK(v.windowId==(detailed ? 1u : 0u));
        }
    }
}

TEST_CASE("business jet keeps six separate scaled panes and a clear forward view") {
    for (bool detailed:{false,true}) {
        const auto body=gen::craftBody(gen::Craft::Jet,detailed);
        const auto probe=[&](glm::vec3 p,glm::vec3 d,bool clear) {
            CAPTURE(detailed); CAPTURE(p.x); CAPTURE(p.y); CAPTURE(p.z);
            const float distance=surfaceDistance(body,p,d,clear);
            CHECK(distance<4.f);
            CHECK(distance<surfaceDistance(body,p,d,!clear));
        };
        probe({0,2.34f,8},{0,0,-1},false);
        for (float side:{-1.f,1.f}) {
            for (float y:{2.1f,2.34f,2.58f})
                probe({side*.26f,y,8},{0,0,-1},y==2.34f);
            for (float z:{4.76f,5.14f,5.24f})
                probe({side*2,2.34f,z},{-side,0,0},z!=5.14f);
        }
        if (detailed) for (float x:{-.12f,0.f,.12f})
            CHECK(opaqueDistance(body,gen::craftSpec(gen::Craft::Jet).eye,{x,-.09f,1})>5.f);
    }
}

TEST_CASE("red-and-white prop plane carries the cabin belly through the cowl below the original windshield") {
    const auto body=gen::craftBody(gen::Craft::Cessna,false);
    for (float z:{.65f,1.68f,1.90f,2.42f,2.92f}) {
        CAPTURE(z);
        float belly=10.f,top=0.f;
        for (const auto& v:body) {
            if (std::abs(v.pos.z-z)>.0001f) continue;
            belly=std::min(belly,v.pos.y);
            top=std::max(top,v.pos.y);
        }
        CHECK(belly>.70f);
        CHECK(belly<.82f);
        CHECK(top-belly>.88f);
    }
    float sill=10.f,width=0.f;
    for (const auto& v:body) {
        if (v.material!=std::uint32_t(Material::CarGlass) || v.pos.z!=1.68f) continue;
        sill=std::min(sill,v.pos.y);
        width=std::max(width,std::abs(v.pos.x));
    }
    CHECK(sill==doctest::Approx(1.32f));
    CHECK(width==doctest::Approx(.58f));
}
