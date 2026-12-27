#pragma once
#include <glm/vec4.hpp>

namespace gen {
// An immutable selection per renderer. One resident atlas covers all LODs.
enum class TreeAge { Mature, Young, Old };
enum class TreeSeason { Summer, Spring, Autumn, Winter };
struct TreeLook {
    TreeAge age = TreeAge::Mature;
    TreeSeason season = TreeSeason::Summer;
    // RGB scales the evergreen albedo. W scales the projected area of a crown.
    glm::vec4 pineTone() const {
        const float area = young() ? .36f : old() ? 1.24f : 1.f;
        switch (season) {
            case TreeSeason::Spring: return {1.33f,1.19f,.89f,area};
            case TreeSeason::Autumn: return {1.14f,.93f,.83f,area};
            case TreeSeason::Winter: return {.88f,.94f,1.31f,area};
            default: return {1,1,1,area};
        }
    }
    bool young() const { return age==TreeAge::Young; }
    bool old() const { return age==TreeAge::Old; }
};
}
