#pragma once

#include "gen/terminal_interior.hpp"

namespace gen::terminal {

// The outline of the six vaulted bays and projecting entrance survives
// to the same range as the terminal. Use one contrasting fascia across
// the two centre bays so that the entrance reads from the gate road.
inline void entrance(MeshBuilder& m,const Frame& h,bool mirror,int lod) {
    m.surface=graphite;
    m.block(h,{{-11.94f,9.85f},{11.94f,13.87f}},15.75f,16.91f,kAllFaces);
    m.surface=amber;
    m.face(h,{{-11.94f,9.84f},{11.94f,9.98f}},16.95f);
    m.surface=light;
    const float dir=mirror ? -1.f : 1.f;
    air_sign::plane(m,h,-8.12f*dir,11.86f,16.97f,3.04f);
    lettering::text(m,h,1.601f*dir,11.86f,lod>=2 ? 17.05f : 16.98f,"TERMINAL",2.63f,mirror);
    if (lod>=2) return;
    m.surface=oak;
    m.block(h,{{-7.94f,4.217f},{7.94f,4.379f}},12.056f,15.947f,kBottom|kFront|kLeft|kRight);
    m.surface=amber;
    m.face(h,{{-8.f,4.315f},{8.f,4.423f}},16.07f);
    m.surface=light;
    lettering::text(m,h,0,4.951f,16.073f,"DEPARTURES",.692f,mirror);
    for (float s:{-1.f,1.f}) {
        m.surface=steel;
        m.block(h,{{s*3.f-.082f,.08f},{s*3.f+.082f,4.18f}},12.025f,12.213f);
        m.surface=amber;
        m.face(h,{{s*3.f-.051f,.1f},{s*3.f+.051f,4.18f}},12.222f);
        m.surface=silver;
        for (float x:{3.f,7.53f}) {
            m.beam(h.at(x*s-.057f,8.48f,11.93f),h.at(x*s-.057f,5.49f,15.612f),
                   {.114f,0,0},{0,.097f,.058f});
        }
        m.surface=light;
        m.quad(h.at(s*5.34f,4.201f,14.f),{2.16f,0,0},{0,0,.088f});
        m.face(h,{{s*6.28f-.98f,4.902f},{s*6.28f+.98f,4.946f}},16.073f);
    }
    if (!lod) {
        m.surface=steel;
        for (int j=0;j<12;++j) {
            const float z=12.19f+.318f*j;
            m.quad(h.at(0,4.208f,z),{7.925f,0,0},{0,0,.021f});
        }
    }
}

inline void canopy(MeshBuilder& m,const Frame& h,bool major,bool mirror,int lod) {
    const Surface fascia=major ? steel : blue;
    for (float side:{-1.f,1.f}) {
        const Frame f=side>0 ? h : backFace(h);
        for (int i=0;i<6;++i) {
            const float x=-30.f+12.f*i;
            const float rise=1.15f-.36f*std::abs(i-2.5f);
            if (side<0 || std::abs(x)>6.f) {
                m.surface=fascia;
                m.block(f,{{x-5.984f,11.47f},{x+5.984f,11.98f+rise*2}},15.91f,16.635f,kAllFaces);
                m.surface=light;
                m.face(f,{{x-5.83f,11.53f},{x+5.83f,11.69f}},16.674f);
            }
            if (lod>=2) continue;
            // Each Y starts on a structural column and bears on the beams
            // of adjacent bays. Keep these braces inside the curtain wall.
            for (float arm:{-1.f,1.f}) {
                m.surface=major ? silver : oak;
                m.beam(f.at(x,6.237f,9.534f),f.at(x+arm*5.741f,11.79f,9.534f),
                       {0,.382f,0},{0,0,.423f});
            }
            m.surface=oak;
            m.block(f,{{x-5.987f,11.765f},{x+5.987f,12.008f}},12.059f,15.89f,kBottom|kLeft|kRight);
            if (lod) continue;
            m.surface=steel;
            m.beam(f.at(x-.109f,8.225f,11.941f),f.at(x-.109f,11.432f,15.783f),
                   {.218f,0,0},{0,.281f,0});
            m.surface=silver;
            for (int j=0;j<3;++j) {
                const float y=8.41f+.746f*j;
                m.block(f,{{x-5.989f,y},{x+5.989f,y+.088f}},12.037f,12.485f,kNoBack);
            }
        }
        if (lod>=2) continue;
        m.surface=oak;
        m.block(f,{{-36,4.099f},{36,4.289f}},11.669f,12.075f,kNoBack);
        m.surface=light;
        // A broad ceiling wash down the central walkway.
        m.quad(f.at(0,11.046f,1.975f),{35.775f,0,0},{0,0,.087f});
        m.surface=steel;
        m.box(f.at(0,11.128f,1.975f),{35.833f,.071f,.17f},kAllFaces);
        // Keep the glazed door clear below the sign.
        m.surface=steel;
        m.block(f,{{-3.416f,4.068f},{3.416f,5.208f}},-11.713f,-11.619f);
        m.surface=light;
        if (!lod) lettering::text(m,f,0,4.63f,-11.602f,side<0 ? "EXIT" : "GATES",.739f,mirror);
    }
    if (lod) return;
    // Ceiling slats bridge the structural ribs. The light rails and the
    // slats stay at distinct heights to avoid flicker at grazing angles.
    m.surface=oak;
    for (int i=-11;i<=11;++i) {
        const float z=.861f*i;
        m.box(h.at(0,11.921f,z),{35.973f,.088f,.232f},kAllFaces&~kTop);
    }
}

inline void boardingArm(MeshBuilder& m,const Frame& hall,int i,bool mirror,int lod) {
    const Frame f{hall.at(24.f*i,0,0),-hall.right,hall.up,-hall.out};
    const char n=char('2'+(mirror ? -i:i));
    m.surface=graphite;
    m.block(f,{{-2.28f,2.994f},{2.28f,6.994f}},32.4f,33.192f);
    m.surface=yellow;
    m.face(f,{{-2.24f,3.067f},{2.24f,3.265f}},33.221f);
    m.surface=light;
    lettering::text(m,f,0,5.038f,33.243f,{&n,1},2.265f,mirror);
    if (lod>=2) return;
    m.surface=steel;
    for (int j=0;j<3;++j) {
        const float z=32.454f+.263f*j;
        m.block(f,{{-2.32f,2.958f},{2.32f,7.029f}},z,z+.119f,kLeft|kRight|kTop|kBottom);
    }
    for (float s:{-1.f,1.f}) {
        const Frame flank{f.at(s*1.85f,0,20.f),-s*f.out,f.up,s*f.right};
        m.surface={Material::Glass,{.089f,.226f,.26f}};
        m.face(flank,{{-7.481f,4.584f},{7.481f,6.434f}},.021f);
        m.surface=blue;
        m.face(flank,{{-7.537f,4.021f},{7.537f,4.539f}},.021f);
        if (lod) continue;
        m.surface=steel;
        for (int j=-4;j<=4;++j) {
            const float x=1.85f*j;
            m.block(flank,{{x-.082f,4.575f},{x+.082f,6.455f}},.01f,.098f);
        }
        m.surface=light;
        m.face(flank,{{-7.436f,6.446f},{7.436f,6.541f}},.094f);
    }
}

inline void finish(MeshBuilder& m,const town::Airfield& a,int lod) {
    if (lod<2) dispenser(m,a,lod);
    if (!town::largeAirport(a)) return;
    const bool mirror=air_sign::reversed(a);
    const Frame h{{-18.f,0,float(a.apronTo())-25.f}};
    entrance(m,h,mirror,lod);
    canopy(m,h,a.widebodyAirport(),mirror,lod);
    for (int i=-1;i<=1;++i) boardingArm(m,h,i,mirror,lod);
    if (lod<2) furnishings(m,h,mirror,lod);
}

} // namespace gen::terminal
