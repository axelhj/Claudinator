#pragma once

#include "grid.hpp"
#include "police/record.hpp"

namespace fire { struct Structure; }
namespace gen { struct Placement; }
namespace town { enum class District : std::uint8_t; }

namespace police {

struct Property {
    glm::vec2 size{};
    double premium=1.;
    static Property at(const gen::Placement& p,town::District area);
    Dollars cost(const fire::Structure* building) const;
};

struct Claim {
    grid::CellCoord cell;
    std::uint64_t seed;
    glm::dvec3 centre;
    Property property;
    Dollars assessed;
    bool automatic;
    unsigned region{};
    Dollars increase(const fire::Structure* building);
    bool open(const fire::Structure* s) const;
};

struct Pad {
    std::uint64_t site;
    int index;
    bool operator==(const Pad&) const=default;
};

struct Helicopter {
    Pad pad;
    Dollars repair=0;
    double due=0.;
    bool away=false;
};

struct Call {
    glm::dvec2 site{};
    double due{};
};

struct Incident {
    Call call;
    double last;
    bool dispatched;
};

// Saved separately from the streamed actors. A pending building assessment
// belongs to a region, while smoke calls and reports use world coordinates.
struct Checkpoint : History {
    std::vector<Claim> costs;
    std::vector<Helicopter> maintenance;
    std::vector<Incident> smoke;
    double closed=-1.,began=-1.;
};

}
