#pragma once

#include "gen/quay_shed.hpp"

namespace gen::quay {

// Flat paint and driving surfaces share the ownership convention of the
// underlying slabs. They have no underside and never need collision boxes.
inline void strip(const auto& s,glm::vec3 at,float w,float d,Surface paint) {
    s.part(at,[&](MeshBuilder& m) {
        m.surface=paint;
        // Asphalt uses U across the lane, V along the direction of travel.
        // On the long loading bays a generic quad put a tyre stripe across
        // the lane every 3.5 metres.
        if (paint.material==Material::Asphalt) {
            const glm::vec3 u=w>d ? glm::vec3(0,0,d) : glm::vec3(w,0,0);
            const glm::vec3 v=w>d ? glm::vec3(w,0,0) : glm::vec3(0,0,-d);
            const float half=std::min(w,d),length=2.f*std::max(w,d);
            m.quad(at-u-v,at+u-v,at+u+v,at-u+v,{-half,0},{half,0},{half,length},{-half,length});
        } else m.quad(at,{w,0,0},{0,0,-d});
    });
}

inline void control(const auto& s,float y) {
    s.part({0,y,-249},[&](MeshBuilder& m) {
        for (float end:{1.f,-1.f}) {
            const Frame g{{0,y,-249.f},{end,0,0},{0,1,0},{0,0,end}};
            m.surface=charcoal;
            m.block(g,{{-7.999f,7.166f},{7.999f,9.948f}},4.837f,5.344f,kAllFaces);
            m.surface=amber;
            m.face(g,{{-7.936f,9.671f},{7.936f,9.888f}},5.379f);
            m.surface=lamp;
            lettering::text(m,g,0,8.448f,5.39f,end<0 ? "CARGO PORT" : "EXIT",1.787f,false);
            if (s.lod>=2) continue;
            for (float side:{-1.f,1.f}) {
                const float x=side*12.f;
                const Frame booth{g.at(x,0,0),g.right,g.up,g.out};
                m.surface=steel;
                m.block(booth,{{-3.548f,1.421f},{3.548f,1.619f}},4.392f,4.609f);
                for (int j=-2;j<=2;++j) {
                    const float u=1.727f*j;
                    m.block(booth,{{u-.074f,1.598f},{u+.074f,3.257f}},4.379f,4.603f);
                }
                m.surface=charcoal;
                m.block(booth,{{-3.413f,.133f},{3.413f,.479f}},4.352f,4.645f);
                const float u=side*3.958f;
                m.block(g,{{u-1.179f,5.73f},{u+1.179f,6.972f}},3.957f,4.832f,kAllFaces);
                m.surface={Material::Lamp,{.126f,1.098f,.576f}};
                m.face(g,{{u-.084f,6.332f},{u+.084f,6.849f}},4.866f);
                m.tri(g.at(u-.47f,6.332f,4.866f),g.at(u,5.931f,4.866f),g.at(u+.47f,6.332f,4.866f),
                      {0,0},{.47f,-.41f},{.94f,0});
                if (s.lod) continue;
                m.surface=lamp;
                m.quad(g.at(u,6.916f,1.124f),g.right*1.893f,g.out*.177f);
                m.surface=amber;
                for (int i=0;i<5;++i)
                    m.quad(booth.at(float(i-2)*1.233f,.879f,4.417f),
                           g.right*.22f,g.right*.354f+g.up*.336f);
            }
        }
    });
}

inline void yard(const auto& s,float y) {
    // Taper the stack-end stripes to a stop before all road crossings.
    for (float side:{-1.f,1.f}) {
        for (int row=0;row<3;++row) {
            const float x=side*(77.f+134.f*row);
            for (float z:{-72.f,-154.f}) {
                for (float edge:{-1.f,1.f}) {
                    strip(s,{x,y+.035f,z+edge*21.561f},51.34f,.146f,amber);
                    strip(s,{x,y+.035f,z+edge*6.073f},51.34f,.145f,fresh);
                }
                if (s.lod>=2) continue;
                for (int i=-4;i<=4;++i)
                    strip(s,{x+12.7f*i,y+.035f,z},2.75f,.081f,amber);
            }
        }
        // Truck routes below the gantries, set back from their rails.
        for (int i=0;i<6;++i) {
            const float x=side*(35.5f+71.f*i);
            for (float z:{9.34f,37.642f}) strip(s,{x,y+.038f,z},35.478f,.127f,fresh);
            if (s.lod>=2) continue;
            for (float z:{16.414f,30.571f})
                for (int j=-2;j<=2;++j)
                    strip(s,{x+14.2f*j,y+.038f,z},3.417f,.138f,amber);
        }
    }
    if (s.lod>=2) return;
    for (float z:{-193.f,-114.f,-32.f}) {
        for (float d:{-8.f,8.f}) {
            strip(s,{0,y+.061f,z+d},6.887f,.18f,fresh);
        }
    }
    for (int i=-5;i<=5;++i) if (i)
        strip(s,{i*1.269f,y+.079f,-236.f},.342f,1.563f,fresh);
}

} // namespace gen::quay
