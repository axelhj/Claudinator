#pragma once

#include "police/dispatch.hpp"
#include "police/claims.hpp"

namespace police {

struct Duty {
    Record record;
    Claims claims;
    Dispatch dispatch;
    SmokeWatch smoke;
    std::vector<glm::dvec2> blips;

    void standDown() {
        dispatch={};
        claims.clear();
        blips.clear();
        record.subdued();
    }
};

}
