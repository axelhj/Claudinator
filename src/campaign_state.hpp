#pragma once

#include "battle_site.hpp"
#include "dugout.hpp"
#include <cstdint>

namespace battle {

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
