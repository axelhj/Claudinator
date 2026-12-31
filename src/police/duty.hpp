#pragma once

#include "police/dispatch.hpp"

namespace police {

struct Duty {
    Record record;
    Dispatch dispatch;
    SmokeWatch smoke;
    std::vector<glm::dvec2> blips;

    void standDown() {
        dispatch={};
        blips.clear();
        record.subdued();
    }
};

}
