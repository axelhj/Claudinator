#include "gen/plants.hpp"
#include "gen/plant_parts.hpp"
#include "tree_detail.hpp"
#include <doctest.h>
#include <algorithm>
#include <utility>
#include <vector>

TEST_CASE("middle tree cards keep continuous crowns and darken their lower edges") {
    for (int model = 0; model < gen::kFirstBush; ++model) {
        CAPTURE(model);
        const auto middle = gen::plantMesh(gen::Model(model), 1);
        CHECK(std::none_of(middle.begin(), middle.end(), [](const Vertex& v) {
            return v.material == std::uint32_t(Material::Leaves) && (v.windowId & 15u) == gen::plant::kSolid;
        }));
        std::vector<std::pair<float, float>> spans;
        for (std::size_t i = 0; i + 5 < middle.size(); i += 6) {
            if (middle[i].material != std::uint32_t(Material::Leaves)) continue;
            const auto pattern = middle[i].windowId & 15u;
            if (pattern == 0u || pattern == 5u) continue;
            const Vertex* low = &middle[i];
            const Vertex* high = &middle[i];
            for (std::size_t j = 1; j < 6; ++j) {
                if (middle[i + j].pos.y < low->pos.y) low = &middle[i + j];
                if (middle[i + j].pos.y > high->pos.y) high = &middle[i + j];
            }
            spans.emplace_back(low->pos.y, high->pos.y);
            if (high->pos.y - low->pos.y > 0.02f)
                CHECK(glm::length(low->color) < glm::length(high->color) * .4f);
        }
        REQUIRE(spans.size() > 20);
        CHECK(spans.size() <= 39);
        if (model < int(gen::Model::PalmA) || model >= int(gen::Model::PineA)) {
            REQUIRE(spans.size() >= 3);
            // The core spans most of the canopy from three different directions.
            float lo = spans.front().first, hi = spans.front().second;
            for (auto [a,b] : spans) { lo = std::min(lo,a); hi = std::max(hi,b); }
            for (int i=0; i<3; ++i) CHECK(spans[i].second-spans[i].first > .45f*(hi-lo));
        }
        std::sort(spans.begin(), spans.end());
        float top = spans.front().second, largestGap = 0;
        for (const auto& [low, high] : spans) {
            largestGap = std::max(largestGap, low - top);
            top = std::max(top, high);
        }
        CAPTURE(largestGap);
        CHECK(largestGap < 0.25f);
    }
}

TEST_CASE("middle tree trunks taper directly above their roots") {
    for (int model = 0; model < gen::kFirstBush; ++model) {
        CAPTURE(model);
        const auto mesh = gen::plantMesh(gen::Model(model), 1);
        int tips = 0;
        for (const auto& v : mesh) {
            if (v.material != std::uint32_t(Material::Bark) || v.pos.y <= 0.0f) continue;
            ++tips;
            CHECK(glm::length(glm::vec2(v.pos.x, v.pos.z)) <= 0.051f);
        }
        CHECK(tips > 0);
    }
}

TEST_CASE("middle live oaks keep the close tree's hanging moss") {
    for (auto model : {gen::Model::LiveOakA, gen::Model::LiveOakB}) {
        const auto near = gen::plantMesh(model, 0), middle = gen::plantMesh(model, 1);
        const auto moss = [](const Vertex& v) {
            return v.material == std::uint32_t(Material::Leaves) && (v.windowId & 15u) == gen::plant::kMoss;
        };
        REQUIRE(std::count_if(near.begin(), near.end(), moss) > 0);
        CHECK(std::count_if(near.begin(), near.end(), moss) == std::count_if(middle.begin(), middle.end(), moss));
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
