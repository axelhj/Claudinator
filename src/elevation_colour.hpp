#pragma once

#include <glm/glm.hpp>

namespace town {

// All sheets use the elevation of this location. A 500 m snow belt
// marks the average snowline, then brown returns so high, permanently
// frozen summits remain distinguishable from the lower snow fields.
inline glm::dvec3 reliefColour(double height,bool desert,bool jungle) {
    const auto base=desert ? glm::dvec3(226,176,107) :
                    jungle ? glm::dvec3(56,135,94) : glm::dvec3(103,164,119);
    const auto hills=desert ? glm::dvec3(208,151,87) :
                     jungle ? glm::dvec3(143,171,101) : glm::dvec3(177,178,132);
    auto c=glm::mix(base,hills,glm::smoothstep(80.,660.,height));
    c=glm::mix(c,glm::dvec3(186,142,99),glm::smoothstep(530.,1170.,height));
    c=glm::mix(c,glm::dvec3(124,85,59),glm::smoothstep(1170.,3310.,height));
    c=glm::mix(c,glm::dvec3(25,24,24),glm::smoothstep(3310.,7800.,height));
    const auto snow=glm::smoothstep(1590.,1690.,height)*(1.-glm::smoothstep(2090.,2190.,height));
    return glm::mix(c,glm::dvec3(235,235,230),snow);
}

}
