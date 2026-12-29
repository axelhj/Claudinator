#pragma once

#include "airfields.hpp"
#include "scene.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace gen::hub_apron {

inline constexpr Surface taxi{Material::Concrete,{.405f,.405f,.39f}};
inline constexpr Surface apron{Material::Concrete,{.565f,.555f,.53f}};
inline constexpr Surface yellow{Material::TrimPaint,{.96f,.72f,.08f}};
inline constexpr Surface safety{Material::TrimPaint,{.78f,.094f,.052f}};

// The PBR shader uses the same UV origins at every streaming distance.
// Runways are always centred in the asphalt shader's road-free UV range.
inline constexpr std::uint32_t grassId=0x41505247u;
inline glm::vec2 uv(double u,double v,town::hub::Rect r,Material material) {
    if (material==Material::Asphalt) {
        if (r.v0>=30. || r.v1<=-30.) return {float(1400.+u-town::hub::crossU),float(v)};
        return {float(1200.+v),float(u)};
    }
    const double w=r.u1-r.u0,d=r.v1-r.v0;
    if (material==Material::Crop) return glm::vec2(w>d ? v:u,w>d ? u:v);
    if (w==2.*town::hub::lane) return {float(1200.+u-(r.u0+r.u1)*.5),float(v)};
    if (d==2.*town::hub::lane) return {float(1200.+v-(r.v0+r.v1)*.5),float(u)};
    return {float(4000.+u),float(v)};
}

// Shared by cell meshes and terrain-draped distant pavement.
template<class Emit>
void concrete(Emit emit) {
    for (auto r : town::hub::taxi) emit(r.u0,r.u1,r.v0,r.v1,taxi,false);
    const auto r=town::hub::apron;
    emit(r.u0,r.u1,r.v0,r.v1,apron,false);
}

// Paint a two-digit heading as seen on final. The terminal may be on
// either side, so use the pilot's right for the digit order.
template<class Context>
void numbers(const Context& c, double end) {
    const auto heading=-end*c.a.along;
    const auto right=glm::dvec2(-heading.y,heading.x);
    const double side=glm::dot(right,c.a.side);
    const double angle=std::atan2(heading.x,-heading.y)*18./std::numbers::pi;
    const int number=(int(std::floor(angle+.500001))+35)%36+1;
    constexpr int segments[]={0x3f,0x06,0x5b,0x4f,0x66,0x6d,0x7d,0x07,0x7f,0x6f};
    for (int digit=0;digit<2;++digit) {
        const int mask=segments[digit ? number%10 : number/10];
        const auto bar=[&](int bit,double x,double y,double w,double h) {
            if (!(mask&(1<<bit))) return;
            const double u=end*(c.a.length*.5-77.-y);
            const double v=side*(x+(digit ? 6.:-6.));
            c.paint(u-h,u+h,v-w,v+w);
        };
        bar(0,0.,10.,4.6,.9);
        bar(1,3.7,5.,.9,4.1);
        bar(2,3.7,-5.,.9,4.1);
        bar(3,0.,-10.,4.6,.9);
        bar(4,-3.7,-5.,.9,4.1);
        bar(5,-3.7,5.,.9,4.1);
        bar(6,0.,0.,4.6,.9);
    }
}

// Parallel swaths of shorter grass between the runway and taxi circuits.
// Keep them off the shared intersections and inside the level platform.
template<class Emit>
void pitches(Emit emit) {
    using namespace town::hub;
    constexpr Surface grass{Material::Crop,{.146f,.252f,.075f}};
    const auto swaths=[&](double from,double to,bool cross) {
        if (cross) emit(crossU+halfWidth+3.,taxiU-lane-3.,from+3.,to-3.,grass,false);
        else emit(from+3.,to-3.,taxiV+lane+3.,-33.,grass,false);
    };
    double start=mainExits.front()+lane;
    for (double u:{mainExits[1],crossU,taxiU,mainExits[2],mainExits[3],
                  mainExits[4],mainExits[5],mainExits[6]}) {
        const double half=u==crossU ? halfWidth : lane;
        if (u!=taxiU) swaths(start,u-half,false);
        start=u+half;
    }
    start=crossExits.front()+lane;
    for (double v:{crossExits[1],crossExits[2],taxiV,0.,crossExits[3],crossExits[4],crossExits[5]}) {
        const double half=v==0. ? 30. : lane;
        swaths(start,v-half,true);
        start=v+half;
    }
}

template<class Context>
void taxiPaint(const Context& c) {
    using namespace town::hub;
    // Yellow wayfinding lines run through parallel taxiways. A double
    // solid and double dashed bar mark the runway hold on each spur.
    const auto link=[&](double u,double v0,double v1,bool cross) {
        const auto mark=[&](double x0,double x1,double y0,double y1) {
            if (cross) c.paint(y0,y1,x0,x1,yellow);
            else c.paint(x0,x1,y0,y1,yellow);
        };
        mark(u-.22,u+.22,std::min(v0,v1),std::max(v0,v1));
        const double d=v1>v0 ? 1. : -1.;
        for (int i=0;i<4;++i) {
            const double y=v1-(32.-i*.7)*d;
            if (i<2) mark(u-15.,u+15.,y-.16,y+.16);
            else for (int j=-7;j<=7;++j) mark(u+2.*j-.6,u+2.*j+.6,y-.16,y+.16);
        }
    };
    for (double u : mainExits) link(u,taxiV,-30.,false);
    for (double v : crossExits) link(v,taxiU,crossU+halfWidth,true);
    c.paint(mainExits.front(),crossU-halfWidth,taxiV-.22,taxiV+.22,yellow);
    c.paint(crossU+halfWidth,mainExits.back(),taxiV-.22,taxiV+.22,yellow);
    c.paint(taxiU-.22,taxiU+.22,crossExits.front(),-30.,yellow);
    c.paint(taxiU-.22,taxiU+.22,30.,crossExits.back(),yellow);

    // Empty hardstands for visiting aircraft with two runway entries,
    // a link to the terminal and a red service road boundary at the back.
    c.paint(267.,910.,101.8,102.2,yellow);
    for (double u : {525.,910.}) c.paint(u-.2,u+.2,30.,102.,yellow);
    for (int i=0;i<4;++i) {
        const double u=582.+92.*i;
        c.paint(u-.2,u+.2,102.,187.,yellow);
        c.paint(u-5.,u+5.,186.7,187.3,yellow);
        for (double s : {-1.,1.}) {
            const double x=u+36.*s;
            c.paint(x-.23,x+.23,136.,195.);
            c.paint(std::min(x,x-s*6.),std::max(x,x-s*6.),194.8,195.2);
        }
    }
    c.paint(507.,933.,201.,201.7,safety);
    for (int i=0;i<35;++i) c.paint(510.+12.*i,516.+12.*i,209.,209.4);
}

// A cargo shed with loading docks beside the service road, plus short
// rows of freight dollies in the pockets between the four 72 m stands.
// Only the solid volumes are submitted to the physics world.
template<class Emit>
void freight(int lod,Emit emit) {
    constexpr Surface steel{Material::CorrugatedSteel,{.64f,.66f,.69f}};
    constexpr Surface roof{Material::CorrugatedSteel,{.18f,.31f,.42f}};
    constexpr Surface blue{Material::TrimPaint,{.04f,.21f,.45f}};
    constexpr Surface metal{Material::Aluminum,{.79f,.81f,.82f}};
    constexpr Surface dark{Material::TrimPaint,{.035f,.043f,.054f}};
    constexpr Surface glass{Material::Glass,{.12f,.25f,.31f}};
    for (float u:{668.f,772.f}) {
        emit(steel,{u,5.f,230.f},{51.9f,5.f,11.f},true);
        emit(roof,{u,10.22f,230.f},{52.f,.22f,11.8f},false);
        emit(glass,{u,8.f,218.9f},{50.f,.94f,.1f},false);
        emit(blue,{u,5.9f,217.f},{51.f,.23f,2.f},true);
        for (float x=u-42.f;x<u+47.f;x+=12.f) {
            emit(dark,{x,2.4f,218.94f},{2.5f,2.4f,.06f},false);
            if (lod>=2) continue;
            emit(steel,{x,2.55f,218.78f},{2.1f,2.05f,.1f},false);
            emit(yellow,{x,.47f,218.6f},{2.3f,.08f,.1f},false);
            for (float s:{-1.f,1.f}) emit(yellow,{x+s*2.35f,.83f,218.54f},{.1f,.83f,.1f},false);
        }
        for (float x=u-34.f;x<u+37.f;x+=34.f)
            emit(metal,{x,11.1f,231.f},{4.f,.66f,1.8f},true);
    }
    for (float u:{628.f,720.f,812.f}) {
        for (int i=0;i<5;++i) {
            const float v=153.f+i*4.5f;
            emit(blue,{u,.55f,v},{1.37f,.2f,1.79f},true);
            emit(i==2 ? roof:metal,{u,1.58f,v},{1.24f,.83f,1.68f},true);
            emit(dark,{u+1.25f,1.58f,v},{.02f,.72f,1.5f},false);
            if (lod>=2) continue;
            emit(yellow,{u,2.42f,v},{.08f,.02f,1.7f},false);
            for (float x:{-1.18f,1.18f}) for (float z:{-1.3f,1.3f})
                emit(dark,{u+x,.2f,v+z},{.12f,.2f,.21f},false);
        }
    }
}

// Only the outside boundary is fenced. Leave the existing gate opening
// and remove the two former fence segments across the runway and taxiway.
template<class Run>
void fence(const town::Airfield& a,double end,double back,double gate,Run run) {
    using namespace town::hub;
    constexpr double lo=left+4.,hi=right-4.;
    const double tip=halfLength+town::kPadEnd-4.,face=a.padFront()+4.;
    run(a.at(-end,back),a.at(lo,back));
    run(a.at(hi,back),a.at(town::kGateU-gate,back));
    run(a.at(town::kGateU+gate,back),a.at(end,back));
    run(a.at(-end,face),a.at(lo,face));
    run(a.at(hi,face),a.at(end,face));
    for (double u:{lo,hi}) {
        run(a.at(u,-tip),a.at(u,face));
        run(a.at(u,back),a.at(u,tip));
    }
    for (double v:{-tip,tip}) run(a.at(lo,v),a.at(hi,v));
}

}
