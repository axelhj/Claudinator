#include "gen/plants.hpp"
#include "gen/plant_parts.hpp"
#include "tree_detail.hpp"
#include <doctest.h>
#include <algorithm>
#include <utility>
#include <vector>

TEST_CASE("whole tree bakes include every branch, root and leaf at every azimuth") {
    for (int model=0;model<gen::kFirstBush;++model) {
        CAPTURE(model);
        auto m = gen::Model(model);
        auto source = gen::plantMesh(m,0);
        auto frame = gen::impostorFrame(source);
        for (int lod : {1,2}) {
            auto v = gen::plantMesh(m,lod);
            REQUIRE(v.size()==12);
            for (int i=0;i<12;++i) {
                CHECK(v[i].material==std::uint32_t(Material::Impostor));
                CHECK(v[i].windowId==std::uint32_t(2*model+(i>=6)));
                if (i<6) {
                    CHECK(v[i].pos.x==doctest::Approx((2*v[i].uv.x-1)*frame.radius).epsilon(.0001));
                    CHECK(v[i].pos.y==doctest::Approx(glm::mix(frame.bottom,frame.top,v[i].uv.y)));
                }
            }
            float area = .5f*(v[1].pos.x+v[2].pos.x)/frame.radius;
            CHECK(area<=1.00001f);
            if (lod==2 && m>=gen::Model::PalmA && m<=gen::Model::PalmC) CHECK(area<.95f);
            float clipped = 0.f;
            for (const auto& x:source) {
                const auto t = (x.pos.y-frame.bottom)/(frame.top-frame.bottom);
                auto w = glm::mix(v[1].pos.x,v[2].pos.x,t);
                clipped = std::max(clipped,glm::length(glm::vec2(x.pos.x,x.pos.z))-w);
            }
            CHECK(clipped<.0001f);
        }
    }
}

TEST_CASE("trees grow lateral limbs and the trunk extends into the leafy crown") {
    for (int model=0;model<gen::kFirstBush;++model) {
        CAPTURE(model);
        float highestWood = 0, lowestLeaf = 100, lateral = 0;
        int moss = 0;
        for (const auto& v : gen::plantMesh(gen::Model(model),0)) {
            if (v.material==std::uint32_t(Material::Bark)) {
                highestWood=std::max(highestWood,v.pos.y);
                if (v.pos.y>1.f) lateral=std::max(lateral,glm::length(glm::vec2(v.pos.x,v.pos.z)));
            } else {
                const auto kind=v.windowId & 15u;
                CHECK(kind!=gen::plant::kSolid);
                if (kind==gen::plant::kMoss) ++moss;
                else lowestLeaf=std::min(lowestLeaf,v.pos.y);
            }
        }
        CHECK(highestWood>lowestLeaf);
        if (model<int(gen::Model::PalmA) || model>=int(gen::Model::PineA)) CHECK(lateral>1.3f);
        if (model==int(gen::Model::LiveOakA) || model==int(gen::Model::LiveOakB)) CHECK(moss>0);
    }
}

TEST_CASE("tree foliage has within-crown hue variation independent of brightness") {
    for (int model=0;model<gen::kFirstBush;++model) {
        CAPTURE(model);
        float lo=100,hi=0;
        for (auto& v:gen::plantMesh(gen::Model(model),0)) {
            if (v.material!=std::uint32_t(Material::Leaves) || (v.windowId&15u)==gen::plant::kMoss) continue;
            const auto c=v.color;
            REQUIRE(c.x>0);
            REQUIRE(c.y>0);
            REQUIRE(c.z>0);
            lo=std::min(lo,c.x/c.y);
            hi=std::max(hi,c.x/c.y);
        }
        CHECK(hi>lo*1.35f);
    }
}

TEST_CASE("palm views share the same curved stem and frond anchor") {
    for (auto model:{gen::Model::PalmA,gen::Model::PalmB,gen::Model::PalmC}) {
        auto near=gen::plantMesh(model,0);
        auto frame=gen::impostorFrame(near);
        for (int lod:{1,2}) {
            auto card=gen::plantMesh(model,lod);
            const auto p=card.front().color;
            glm::vec3 boot((p.x-.5f)*2*frame.radius,glm::mix(frame.bottom,frame.top,p.z),
                           (p.y-.5f)*2*frame.radius);
            int roots=0;
            for (const auto& v:near) if ((v.windowId&15u)==gen::plant::kFrond &&
                v.material==std::uint32_t(Material::Leaves) && v.uv==glm::vec2(0,.5f)) {
                CHECK(glm::distance(v.pos,boot)<.0001f);
                ++roots;
            }
            CHECK(roots>=2*26);
            for (int i=0;i<6;++i) CHECK(card[i].color==p);
            CHECK(p.z>.5f);
            CHECK(p.z<1.f);
        }
    }
}

TEST_CASE("tree quality responds to sustained work time and recovers without threshold jumps") {
    TreeDetail detail;
    CHECK(detail.farDistance() == gen::kTreeFar);
    detail.sample(80, 1.f / 60);
    CHECK(detail.farDistance() > gen::kTreeFar * .98f);
    for (int i = 0; i < 1200; ++i) detail.sample(40, 1.f / 60);
    const float stressed = detail.farDistance();
    CHECK(stressed == doctest::Approx(gen::kTreeFar * .6f));
    CHECK(detail.nearDistance() == doctest::Approx(gen::kTreeNear * .6f));
    detail.sample(5, 1.f / 60);
    CHECK(detail.farDistance() < stressed + 1);
    for (int i = 0; i < 3600; ++i) detail.sample(5, 1.f / 60);
    CHECK(detail.farDistance() > gen::kTreeFar - 1);
}
TEST_CASE("tree quality ignores stalls and holds its hysteresis band") {
    TreeDetail detail;
    detail.sample(1000, 1);
    detail.sample(-1, .01f);
    CHECK(detail.farDistance() == gen::kTreeFar);
    for (int i = 0; i < 600; ++i) detail.sample(10, 1.f / 60);
    CHECK(detail.farDistance() == gen::kTreeFar);
}
