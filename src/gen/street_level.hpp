#pragma once

#include <cstdint>

namespace gen {

// Sides are viewed from inside, looking toward the street (+Z).
enum class StreetLevel : std::uint8_t { Housing=0, LeftShop=1, RightShop=2, Shops=3 };

constexpr bool shopSide(StreetLevel use,bool right) {
    return (unsigned(use)&(right ? 2u : 1u))!=0;
}

constexpr bool shopBay(StreetLevel use,int bay,int bays) {
    return bay!=bays/2 && shopSide(use,bay>bays/2);
}

constexpr bool shopDoor(StreetLevel use,int bay,int bays) {
    if (!shopBay(use,bay,bays)) return false;
    const int entry=(bays-1)/4;
    return bay==entry || bay==bays-1-entry;
}

}
