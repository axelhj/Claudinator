#pragma once

#include <glm/glm.hpp>

#include <array>
#include <cstdint>

namespace police {

// Retain the nearest siren and rotor separately. Record the world
// position so a moving review camera can pan and attenuate them again.
struct Signal {
    std::uint64_t id=0;
    glm::dvec3 at{};
    float gain=0.f;
    bool rapid=false;
};

using Signals=std::array<Signal,2>;

inline void blend(Signals& at,const Signals& next,double t) {
    for (unsigned i=0;i<at.size();++i) if (at[i].gain>0.f && at[i].id==next[i].id) {
        at[i].at=glm::mix(at[i].at,next[i].at,t);
        at[i].gain=glm::mix(at[i].gain,next[i].gain,float(t));
    }
}

}
