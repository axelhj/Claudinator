#pragma once

#include "terrain.hpp"
#include "quarry.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace town {

// At regional scales a single pixel may cross many contour lines. Use
// the actual terrain heights with a Sobel slope and northwest lighting
// instead of darkening every pixel that spans an elevation interval.
struct ReliefPoint {
    float height,shore,hills,rock,excavation;
    bool desert,jungle;
};

inline ReliefPoint reliefPoint(const terrain::Island& land,glm::dvec2 p,double pitch) {
    const auto s=land.sample(p);
    ReliefPoint point{float(s.height),float(s.shore),float(s.weight[1]),float(s.weight[2]),0.f,
                      land.desert(),land.jungle()};
    const auto* sites=pitch<96. ? land.quarries() : nullptr;
    if (const auto* q=sites ? sites->near(p) : nullptr) {
        const auto cut=q->surface(p,s.height);
        point.height=float(cut.height);
        point.excavation=cut.exposed;
    }
    return point;
}

// Trace one antialiased line per 50 metres. A contour fades out when
// the slope packs its neighbours too close to resolve at this scale.
inline double reliefContour(double h,double step) {
    if (h<25. || step<=0. || step>=20.) return 0.;
    const double band=std::round(h/50.);
    const double distance=std::abs(h-band*50.)/step;
    const bool index=int(band)%5==0;
    return (index ? .26 : .16)*(1.-glm::smoothstep(6.,20.,step))*
           (1.-glm::smoothstep(.15,index ? 1.15 : .86,distance));
}

inline glm::dvec3 reliefColour(double height,bool desert,bool jungle) {
    const auto base=desert ? glm::dvec3(226,176,107) :
                    jungle ? glm::dvec3(56,135,94) : glm::dvec3(103,164,119);
    const auto hills=desert ? glm::dvec3(193,133,81) :
                     jungle ? glm::dvec3(143,171,101) : glm::dvec3(177,178,132);
    const auto rock=desert ? glm::dvec3(144,90,64) : glm::dvec3(149,139,130);
    auto c=glm::mix(base,hills,glm::smoothstep(80.,660.,height));
    c=glm::mix(c,rock,glm::smoothstep(610.,1510.,height));
    return glm::mix(c,desert ? glm::dvec3(214,176,144) : glm::dvec3(229,236,237),
                    glm::smoothstep(1500.,2440.,height));
}

template<class Source>
inline std::vector<std::uint8_t> reliefPixels(int size,double half,glm::dvec2 origin,Source source) {
    const double pitch=2.*half/size;
    std::vector<std::uint8_t> out(std::size_t(size)*size*4,255);
    const double local=1.-glm::smoothstep(16.,128.,pitch);
    std::vector<ReliefPoint> terrain(std::size_t(size)*size);
    for (int y=0;y<size;++y) for (int x=0;x<size;++x) {
        const auto p=origin+(glm::dvec2(x,y)+.5-.5*size)*pitch;
        terrain[y*size+x]=source(p,pitch);
    }
    const auto h=[&](int x,int y) {
        const auto i=std::clamp(y,0,size-1)*size+std::clamp(x,0,size-1);
        return std::max(0.,double(terrain[i].height));
    };
    const glm::dvec3 light=glm::normalize(glm::dvec3(-1.,1.24,-1.));
    const double gain=std::clamp(2.+.002*pitch,2.,28.)/(8.*pitch);
    for (int y=0;y<size;++y) for (int x=0;x<size;++x) {
        const auto i=y*size+x;
        const auto p=terrain[i];
        glm::dvec3 c;
        if (p.height<0.f) {
            const double shelf=1.-glm::smoothstep(0.,2.8*pitch+1300.,-double(p.shore));
            const double coast=1.-glm::smoothstep(0.,42.,-double(p.height));
            c=glm::mix(glm::dvec3(19,53,78),glm::dvec3(47,124,145),glm::mix(shelf,coast,local));
        } else {
            const double l=h(x-1,y),r=h(x+1,y),u=h(x,y-1),d=h(x,y+1);
            const double nw=h(x-1,y-1),ne=h(x+1,y-1),se=h(x+1,y+1),sw=h(x-1,y+1);
            const double gx=gain*(ne+2.*r+se-nw-2.*l-sw);
            const double gy=gain*(sw+2.*d+se-nw-2.*u-ne);
            const auto normal=glm::normalize(glm::dvec3(-gx,1.,-gy));
            const double high=.46*p.height+.12*(l+r+u+d)+.015*(nw+ne+sw+se);
            c=reliefColour(high,p.desert,p.jungle);
            if (local>0.) {
                const double grade=std::hypot(gx,gy);
                if (!p.desert) {
                    c*=1.-local*.15*p.hills;
                    const double crag=std::max(glm::smoothstep(.45,1.3,grade),.5*p.rock);
                    c=glm::mix(c,glm::dvec3(145,137,123),local*crag*(1.-glm::smoothstep(1500.,2400.,high)));
                }
                if (p.excavation>0.f)
                    c=glm::mix(c,glm::dvec3(187,159,127),local*p.excavation);
                c*=1.-local*reliefContour(p.height,grade/(8.*gain));
            }
            const double ridge=std::clamp((p.height-high)/(35.+.025*pitch),-1.,1.);
            c*=.59+.62*std::max(0.,glm::dot(normal,light))+.08*ridge;
            c=glm::mix(glm::dvec3(233,214,158),c,glm::smoothstep(0.,std::max(5.,pitch*1.1),double(p.shore)));
        }
        for (int k=0;k<3;++k) out[4*i+k]=std::uint8_t(std::clamp(c[k]+.5,0.,255.));
    }
    return out;
}

inline std::vector<std::uint8_t> mapRelief(const terrain::Island& land,int size,double half,glm::dvec2 origin) {
    return reliefPixels(size,half,origin,[&](auto at,double pitch) {
        return reliefPoint(land,at,pitch);
    });
}

}
