#pragma once

#include "battle_site.hpp"
#include "dugout.hpp"
#include <cstdint>

namespace battle {

// Replay only changes made outside Battle's seeded simulation. A worker
// may have started turn N+1 while turn N is still visible to the player.
struct Loss {
    int turn{};
    std::uint32_t key{};
};

struct FrontState {
    Site site{};
    int turn{};
    double fraction{}, clock{}, delay{}, remaining{};
    bool retired{};
    std::vector<Loss> losses;
    std::vector<Dugout> dugouts;
    std::vector<int> surveyed;
};

struct CampaignState {
    unsigned nextSeed{};
    std::vector<FrontState> fronts;
};

}
