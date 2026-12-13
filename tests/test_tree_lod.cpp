#include "gen/plants.hpp"
#include <doctest.h>
#include <algorithm>
#include <utility>
#include <vector>

TEST_CASE("middle tree cards keep continuous crowns and darken their lower edges") {
    for (int model = 0; model < gen::kFirstBush; ++model) {
        CAPTURE(model);
        const auto middle = gen::plantMesh(gen::Model(model), 1);
        std::vector<std::pair<float, float>> spans;
        for (std::size_t i = 0; i + 5 < middle.size(); i += 6) {
            if (middle[i].material != std::uint32_t(Material::Leaves)) continue;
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
        CHECK(spans.size() <= 60);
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
