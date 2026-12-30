#pragma once

#include "gen/facade.hpp"

#include <string_view>

namespace gen::stone::historic {

enum class Emblem { Book, Compass, Gift, Quill };
struct Trade {
    std::string_view title;
    glm::vec3 paint;
    Emblem emblem;
};
inline Trade trade(std::uint64_t seed) {
    constexpr Trade trades[]={{"LIVRES",{.061f,.161f,.141f},Emblem::Book},
                             {"CARTES",{.075f,.125f,.206f},Emblem::Compass},
                             {"CADEAUX",{.301f,.086f,.073f},Emblem::Gift},
                             {"ATELIER",{.091f,.207f,.224f},Emblem::Quill}};
    return trades[rng::hash(seed,0x7171)%4];
}

inline bool shopFacade(const FacadeSpec& s) {
    return s.groundOwn && s.ground.arch && s.ground.glass==Glass::Shop && s.doorSpec.arch;
}

// Ordinary signs occupy all 32 names in bits 1..5. Reserve just four
// of the 256 low-byte room codes for historic shop displays (stock 32..35
// in window_display.glsl). Retain the presence bit, circuit, glazing
// class and remaining room seed. An ordinary collision flips only bit 8,
// outside the ordinary sign identifier.
inline constexpr std::uint32_t kMerchantTag=0x1f8u;
inline std::uint32_t stockId(std::uint32_t id,const FacadeSpec& s,int floor) {
    if (floor==0 && shopFacade(s))
        return (id&~0x1feu) | kMerchantTag | (std::uint32_t(trade(s.seed).emblem)<<1);
    return (id&kMerchantTag)==kMerchantTag ? id^0x100u : id;
}

}
