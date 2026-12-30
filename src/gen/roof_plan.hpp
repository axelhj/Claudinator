#pragma once

#include "gen/office_roof.hpp"

namespace gen::rooftop {

enum class Fixture { AirHandler, Tank, FlowerBed, Collector, ShadePost, Shade };

// One footprint plan feeds both mesh and collision. The landing and
// stairs stay on one side. Services, planting and solar collectors use
// the opposite side, with a cross-aisle at least 1.2 m wide.
template<class Emit>
inline void layout(Footprint roof,Footprint stairs,float h,std::uint64_t seed,
                   bool tank,bool residential,Emit emit) {
    const auto unit=roofUnit(roof,stairs,h);
    const auto c=(unit.min+unit.max)*.5f;
    if (tank) {
        emit(Fixture::Tank,LocalBox{unit.min-glm::vec3(.27f,0,.68f),
                                   unit.max+glm::vec3(.27f,4.8f,.68f)});
    } else if (!residential) emit(Fixture::AirHandler,unit);
    else if (seed%3==2 && roof.size().x>14.f) {
        for (float dx:{-2.3f,2.3f}) for (float dz:{-1.55f,1.55f}) {
            const float x=c.x+dx,z=c.z+dz;
            emit(Fixture::ShadePost,LocalBox{{x-.085f,h,z-.085f},{x+.085f,h+2.48f,z+.085f}});
        }
        emit(Fixture::Shade,LocalBox{{c.x-2.53f,h+2.48f,c.z-1.8f},{c.x+2.53f,h+2.735f,c.z+1.8f}});
    }

    const auto style=rng::hash(seed,0xF63C);
    if (style%6==0) return;
    const bool left=stairs.centre().x>roof.centre().x;
    const float room=left ? stairs.min.x-roof.min.x : roof.max.x-stairs.max.x;
    const float width=std::min({room-3.1f,roof.size().x*.562f,8.48f});
    const float depth=std::min(4.26f,roof.size().y-7.92f);
    if (width<3.41f || depth<2.1f) return;
    const float x=left ? roof.min.x+1.37f : roof.max.x-1.37f-width, z=roof.min.y+1.25f;
    if (residential || style%6<=2) {
        for (float start:{z,z+depth-.796f})
            emit(Fixture::FlowerBed,LocalBox{{x,h,start},{x+width,h+.679f,start+.796f}});
    } else if (style%6<=4) {
        // Each bank sits on its own rack, leaving a gap between banks.
        const int rows=depth>=3.37f ? 2 : 1;
        const float span=std::min(depth/rows,2.22f);
        for (int i=0;i<rows;++i) {
            const float start=z+i*span;
            emit(Fixture::Collector,LocalBox{{x,h,start},{x+width,h+.697f,start+span-.13f}});
        }
    } else {
        const float end=std::min(width,6.6f);
        emit(Fixture::AirHandler,LocalBox{{x,h,z},{x+end,h+1.58f,z+1.986f}});
    }
}

} // namespace gen::rooftop
