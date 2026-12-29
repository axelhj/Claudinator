#pragma once
#include "mesh.hpp"

#include <cmath>
#include <numbers>

namespace gen::car_detail {
inline void steeringLoop(MeshBuilder& m,float radius,float half,int segments,const Surface* mark=nullptr) {
    constexpr float tau=2.f*std::numbers::pi_v<float>;
    const auto at=[](float a){return glm::vec3(std::cos(a),std::sin(a),0);};
    const auto base=m.surface;
    // Join the faces at radial sections. Separate beams would leave
    // overlapping surfaces on both sides of the rim at each bend.
    const float outer=radius+half, inner=radius-half;
    const glm::vec3 z(0,0,half);
    const auto face = [&](glm::vec3 a,glm::vec3 b,glm::vec3 c,glm::vec3 d) {
        const float u=glm::length(a-b),v=glm::length(a-d);
        m.quad(a,b,c,d,{0,0},{u,0},{u,v},{0,v});
    };
    for (int i=0;i<segments;++i) {
        const auto a=at(tau*i/segments), b=at(tau*((i+1)%segments)/segments);
        m.surface=mark && i==segments/4 ? *mark : base;
        face(a*outer-z,a*inner-z,b*inner-z,b*outer-z);
        face(a*inner+z,a*outer+z,b*outer+z,b*inner+z);
        face(a*outer-z,b*outer-z,b*outer+z,a*outer+z);
        face(a*inner+z,b*inner+z,b*inner-z,a*inner-z);
    }
}
}
