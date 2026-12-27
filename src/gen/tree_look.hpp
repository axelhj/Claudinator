#pragma once

namespace gen {
// An immutable selection per renderer. One resident atlas covers all LODs.
enum class TreeAge { Mature, Young, Old };
enum class TreeSeason { Summer, Spring, Autumn, Winter };
struct TreeLook {
    TreeAge age = TreeAge::Mature;
    TreeSeason season = TreeSeason::Summer;
    bool young() const { return age==TreeAge::Young; }
    bool old() const { return age==TreeAge::Old; }
};
}
