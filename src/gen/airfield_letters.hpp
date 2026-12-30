#pragma once

#include "airfields.hpp"
#include "gen/service_letters.hpp"

namespace gen::air_sign {

inline bool reversed(const town::Airfield& a) {
    return a.along.x*a.side.y-a.along.y*a.side.x<0.;
}

// Plane silhouette on vertical wayfinding signs and apron markers.
inline void plane(MeshBuilder& m,const Frame& f,float x,float y,float depth,float h) {
    const auto at=[&](float u,float v){return f.at(x+h*u,y+h*v,depth);};
    m.face(f,{{x-.055f*h,y-.47f*h},{x+.055f*h,y+.426f*h}},depth);
    m.tri(at(-.055f,.426f),at(.055f,.426f),at(0,.5f),{0,0},{.11f,0},{.055f,.074f});
    for (float side : {-1.f,1.f}) {
        const auto wing=[&](float span,float start,float width,float sweep,float tip) {
            const auto a=at(.055f*side,start), b=at(side*span,start-sweep);
            const auto c=at(side*span,start-sweep+tip),d=at(.055f*side,start+width);
            if (side>0) m.quad(a,b,c,d,{0,0},{span,0},{span,tip},{0,width});
            else m.quad(a,d,c,b,{0,0},{0,width},{span,tip},{span,0});
        };
        wing(.467f,.028f,.161f,.152f,.073f);
        wing(.178f,-.421f,.087f,.054f,.055f);
    }
}
} // namespace gen::air_sign
