                                                                                             
                                                                               
#pragma once

#include <glm/glm.hpp>

#include <algorithm>

inline constexpr glm::ivec2 kShotSize{1280, 720}, kPlaySize{1920, 1080};

                                                              
inline glm::ivec2 windowSize(glm::ivec2 usable, bool shot) {
    if (shot) return kShotSize;
    if (usable.x <= 0 || usable.y <= 0) return kPlaySize;
                                                  
    const float fit = std::min({1.0f, float(usable.x - 16) / float(kPlaySize.x), float(usable.y - 48) / float(kPlaySize.y)});
    return glm::max(glm::ivec2(glm::vec2(kPlaySize) * fit), kShotSize / 2);
}
